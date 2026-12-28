// 受動ブザー（GPIO19）を PWM で簡易スピーカーとして使い、チャイムと ESP32 から届く音声を鳴らす。
// 搬送波は約64kHz。声の波形に合わせてデューティ比を変える。
#pragma once

#include <Arduino.h>
#include <hardware/irq.h>
#include <hardware/pwm.h>
#include <math.h>

#include "d1_link.h"

namespace voice {

constexpr uint PIN_BUZZER = 19;
constexpr int  OVERSAMPLE = 4;                                             // 1サンプルあたりの PWM 周期
constexpr int  WRAP = F_CPU / (d1link::VOICE_RATE * OVERSAMPLE);           // 133MHz で 2078
constexpr int  MID  = WRAP / 2;
constexpr uint32_t RING    = 48 * 1024;                                    // 3秒分（2の累乗でなくてよい）
constexpr uint32_t PREROLL = d1link::VOICE_RATE / 4;                       // チャイムなしのとき、鳴らす前に溜める量

static int16_t ring[RING];
static volatile uint32_t writePos = 0, readPos = 0;   // 通し番号。差が溜まっている量
static volatile bool     starved = false;
static bool     active = false, playing = false, ended = false;
static uint32_t gaps = 0, badFrames = 0, lastFrameMs = 0;

//==================== 再生 ====================
//--- PWM の1周期ごとに、前後のサンプルを直線補間して入れる ---
static void __not_in_flash_func(onPwmWrap)() {
  static int phase = 0, prev = 0, next = 0;
  pwm_clear_irq(pwm_gpio_to_slice_num(PIN_BUZZER));
  if (phase == 0) {
    prev = next;
    if (readPos != writePos) {
      next = ring[readPos % RING];
      readPos = readPos + 1;
    } else {
      next = 0;
      starved = true;
    }
  }
  int v = (prev + (next - prev) * phase / OVERSAMPLE) * MID / d1link::VOICE_FULL;
  if (v > MID - 1) v = MID - 1;
  if (v < 1 - MID) v = 1 - MID;
  pwm_set_gpio_level(PIN_BUZZER, MID + v);
  phase = (phase + 1) % OVERSAMPLE;
}

//--- 無音の間はコイルに電流を流さない。中央値まではゆっくり動かし「プツッ」という音を抑える ---
static void ramp(bool up) {
  for (int i = 0; i <= 256; i++) {
    pwm_set_gpio_level(PIN_BUZZER, MID * (up ? i : 256 - i) / 256);
    delayMicroseconds(100);
  }
}

static void play() {
  ramp(true);
  starved = false;
  pwm_set_irq_enabled(pwm_gpio_to_slice_num(PIN_BUZZER), true);
  playing = true;
}

static void put(int16_t v) {
  if (writePos - readPos >= RING) return;   // あふれた分は捨てる
  ring[writePos % RING] = v;
  writePos = writePos + 1;
}

static void putTone(float hz, float seconds, float endLevel) {
  const uint32_t n = (uint32_t)(seconds * d1link::VOICE_RATE);
  // 正弦波の漸化式（RP2040 は sin の計算が遅いため）
  const float w = 2 * (float)M_PI * hz / d1link::VOICE_RATE, k = 2 * cosf(w), decay = powf(endLevel, 1.0f / n);
  float a = 0, b = sinf(w), level = d1link::VOICE_FULL * 1.5f;   // 少し頭打ちにして音量を稼ぐ
  for (uint32_t i = 0; i < n; i++) {
    const float edge = i < 32 ? i / 32.0f : (n - i < 32 ? (n - i) / 32.0f : 1);
    put((int16_t)(a * level * edge));
    const float c = k * b - a;
    a = b; b = c;
    level *= decay;
  }
}

//--- 「ピンポン」。ブザーが最もよく鳴る 2.7kHz から始める ---
static void putChime() {
  putTone(2700, 0.20f, 0.6f);
  putTone(2160, 0.40f, 0.1f);
  for (uint32_t i = 0; i < d1link::VOICE_RATE / 10; i++) put(0);
}

static void begin() {
  gpio_set_function(PIN_BUZZER, GPIO_FUNC_PWM);
  const uint slice = pwm_gpio_to_slice_num(PIN_BUZZER);
  pwm_config c = pwm_get_default_config();
  pwm_config_set_wrap(&c, WRAP - 1);
  pwm_init(slice, &c, true);
  pwm_set_gpio_level(PIN_BUZZER, 0);
  irq_set_exclusive_handler(PWM_IRQ_WRAP, onPwmWrap);
  irq_set_enabled(PWM_IRQ_WRAP, true);
}

//==================== 受信 ====================
static uint8_t frame[d1link::FRAME_HEAD + d1link::FRAME_DATA + 1];
static size_t  got = 0;

//--- "SAY" を受けたら呼ぶ。以後 active の間、Serial1 の入力はすべて feed に渡す ---
static void start(bool chime) {
  writePos = readPos;
  got = 0;
  gaps = badFrames = 0;
  ended = playing = false;
  active = true;
  if (chime) { putChime(); play(); }
  Serial1.print("READY\n");
  lastFrameMs = millis();
}

static void handleFrame(uint8_t kind) {
  lastFrameMs = millis();
  if (kind == d1link::FRAME_END) { ended = true; return; }
  if (kind == d1link::FRAME_STOP) {
    noInterrupts();
    readPos = writePos;
    interrupts();
    ended = true;
    return;
  }
  d1link::Adpcm codec;
  codec.pred  = (int16_t)(frame[2] | (frame[3] << 8));
  codec.index = frame[4] > 88 ? 88 : frame[4];
  for (size_t i = 0; i < kind; i++) {
    const uint8_t b = frame[d1link::FRAME_HEAD + i];
    put(codec.decode(b & 15));
    put(codec.decode(b >> 4));
  }
}

static void feed(uint8_t c) {
  if (got == 0 && c != d1link::FRAME_SYNC) return;
  frame[got++] = c;
  if (got < 2) return;
  const uint8_t kind = frame[1];
  const size_t  body = d1link::FRAME_HEAD + (kind == d1link::FRAME_STOP ? 0 : kind);
  if (body > d1link::FRAME_HEAD + d1link::FRAME_DATA) { got = 0; badFrames++; return; }
  if (got < body + 1) return;
  got = 0;
  if (d1link::crc8(frame + 1, body - 1) == frame[body]) handleFrame(kind);
  else badFrames++;
}

//--- active の間、loop から呼び続ける ---
static void update() {
  if (!ended && millis() - lastFrameMs > d1link::FRAME_TIMEOUT_MS) ended = true;
  const uint32_t queued = writePos - readPos;
  if (!playing && (queued >= PREROLL || (ended && queued > 0))) play();
  if (playing && starved && !ended) { gaps++; starved = false; }
  if (!ended || queued > 0) return;

  if (playing) {
    delay(2);   // 最後のサンプルを出し切る
    pwm_set_irq_enabled(pwm_gpio_to_slice_num(PIN_BUZZER), false);
    ramp(false);
    playing = false;
  }
  active = false;
  Serial1.printf("DONE %lu %lu\n", (unsigned long)gaps, (unsigned long)badFrames);
  Serial.printf("voice: gaps %lu, bad frames %lu\n", (unsigned long)gaps, (unsigned long)badFrames);
}

}  // namespace voice
