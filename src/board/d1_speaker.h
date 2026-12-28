// 合成音声をブザー用に加工し、ADPCM のフレームにして RP2040 へ送る（プロトコルは include/d1_link.h）。
// 音声合成のタスクから呼ばれる。起動後は Serial2 をここだけが使う。
#pragma once

#include <Arduino.h>
#include <KoyoriNano.h>

#include "d1_link.h"
#include "d1_voice.h"

class D1Speaker : public KoyoriOutput {
  D1VoiceFx fx_;
  d1link::Adpcm codec_;
  uint8_t  frame_[d1link::FRAME_HEAD + d1link::FRAME_DATA + 1];
  size_t   bytes_ = 0;         // フレームに入れた ADPCM のバイト数
  bool     half_ = false;      // 1バイトの前半（下位4ビット）まで入れた
  bool     started_ = false;
  volatile bool chime_ = false;

  static bool readLine(char* line, size_t size, uint32_t timeoutMs) {
    size_t n = 0;
    for (uint32_t start = millis(); millis() - start < timeoutMs;) {
      while (Serial2.available()) {
        const char c = (char)Serial2.read();
        if (c == '\n') { line[n] = 0; return true; }
        if (n + 1 < size) line[n++] = c;
      }
      delay(1);
    }
    return false;
  }

  bool start() {
    while (Serial2.available()) Serial2.read();
    Serial2.printf("\nSAY %d\n", chime_ ? 1 : 0);
    char line[d1link::MAX_LINE];
    if (!readLine(line, sizeof(line), 500) || strcmp(line, "READY") != 0) return false;
    chime_ = false;
    fx_.reset();
    codec_ = d1link::Adpcm();
    bytes_ = 0;
    half_ = false;
    return started_ = true;
  }

  static void sendMark(uint8_t kind) {
    uint8_t mark[d1link::FRAME_HEAD + 1] = { d1link::FRAME_SYNC, kind, 0, 0, 0, 0 };
    mark[d1link::FRAME_HEAD] = d1link::crc8(mark + 1, d1link::FRAME_HEAD - 1);
    Serial2.write(mark, sizeof(mark));
  }

  void add(int16_t v) {
    uint8_t* data = frame_ + d1link::FRAME_HEAD;
    if (bytes_ == 0 && !half_) {   // フレームの先頭に、復号に必要な状態を入れる
      frame_[0] = d1link::FRAME_SYNC;
      frame_[2] = (uint8_t)(codec_.pred & 0xFF);
      frame_[3] = (uint8_t)((codec_.pred >> 8) & 0xFF);
      frame_[4] = (uint8_t)codec_.index;
    }
    const uint8_t code = codec_.encode(v);
    if (!half_) data[bytes_] = code;
    else        data[bytes_++] |= code << 4;
    half_ = !half_;
    if (bytes_ == d1link::FRAME_DATA) flush();
  }

  void flush() {
    if (half_) { bytes_++; half_ = false; }
    if (bytes_ == 0) return;
    frame_[1] = (uint8_t)bytes_;
    const size_t body = d1link::FRAME_HEAD + bytes_;
    frame_[body] = d1link::crc8(frame_ + 1, body - 1);
    Serial2.write(frame_, body + 1);   // 送信が追いつくまで待つので、合成はここで足並みがそろう
    bytes_ = 0;
  }

public:
  //--- 次に話し始めるとき、先にチャイムを鳴らす ---
  void chime() { chime_ = true; }

  bool write(const int16_t* pcm, size_t n) override {
    if (!started_ && !start()) return false;
    while (n--) fx_.push(*pcm++, [this](int16_t v) { add(v); });
    return true;
  }

  //--- RP2040 が鳴らし終わるまで待つ ---
  bool finish(const std::atomic<bool>& cancel) override {
    if (!started_) return false;
    started_ = false;
    bool stopped = cancel.load();
    if (!stopped) flush();
    sendMark(stopped ? d1link::FRAME_STOP : d1link::FRAME_END);
    char line[d1link::MAX_LINE];
    for (uint32_t start = millis(); millis() - start < 8000;) {
      if (!stopped && cancel.load()) {
        stopped = true;
        sendMark(d1link::FRAME_STOP);
      }
      unsigned gaps, bad;
      if (readLine(line, sizeof(line), 50) && sscanf(line, "DONE %u %u", &gaps, &bad) == 2) {
        if (gaps || bad) Serial.printf("ブザーの音声: 途切れ %u 回、壊れたフレーム %u 個\n", gaps, bad);
        return !stopped;
      }
    }
    return false;
  }
};
