// SenseCAP Indicator D1 内の ESP32-S3 ⇔ RP2040 間 UART プロトコル。
// microSD は RP2040 側にしか配線されていないため、ESP32 が要求してファイルを受け取る。
//
//   要求: "GET <パス>\n"
//   応答: "OK <バイト数> <CRC32(16進8桁)>\n" ＋ 本体
//         "ERR NOSD\n"    カードがない・マウントできない
//         "ERR NOFILE\n"  ファイルがない
//         "ERR TOOBIG\n"  上限を超えている
//         "ERR READ\n"    読み取り中のエラー
//
// 音声（ブザーも RP2040 側にしか配線されていない）:
//   "VOICE?\n"          → "VOICE 1\n"    音声に対応しているかの確認
//   "SAY <0|1>\n"       → "READY\n"      1 ならチャイムを鳴らしてから話す
//     続けて ESP32 がフレームを送り、鳴らし終わると "DONE <途切れ> <壊れたフレーム>\n" が返る。
//     フレーム: SYNC, 長さ, 予測値(下位, 上位), 添字, ADPCM..., CRC-8（長さから本体の終わりまで）
//     長さが FRAME_END なら終わり、FRAME_STOP なら直ちに中止（どちらも本体なし）
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace d1link {

constexpr uint32_t BAUD      = 115200;
constexpr size_t   MAX_FILE  = 64 * 1024;
constexpr size_t   MAX_LINE  = 64;

//--- CRC-32 (IEEE 802.3)。先頭は crc = 0 で呼び、続きは戻り値を渡す ---
inline uint32_t crc32(uint32_t crc, const uint8_t* data, size_t len) {
  crc = ~crc;
  while (len--) {
    crc ^= *data++;
    for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
  }
  return ~crc;
}

//==================== 音声 ====================
constexpr uint32_t VOICE_RATE  = 16000;   // 4bit ADPCM で毎秒 8KB。115200bps で実時間より速く送れる
constexpr int      VOICE_FULL  = 4096;    // ブザーの振れ幅いっぱいにあたる値。超えた分は RP2040 が頭打ちにする
constexpr uint8_t  FRAME_SYNC  = 0xA5;
constexpr uint8_t  FRAME_DATA  = 128;     // 1フレームの ADPCM の最大バイト数（256サンプル）
constexpr uint8_t  FRAME_END   = 0;
constexpr uint8_t  FRAME_STOP  = 0xFF;
constexpr size_t   FRAME_HEAD  = 5;       // SYNC から添字まで
constexpr uint32_t FRAME_TIMEOUT_MS = 2000;   // フレームがこの時間届かなければ終わりとみなす

inline uint8_t crc8(const uint8_t* data, size_t len) {
  uint8_t crc = 0;
  while (len--) {
    crc ^= *data++;
    for (int i = 0; i < 8; i++) crc = (crc & 0x80) ? (uint8_t)(crc << 1) ^ 0x07 : (uint8_t)(crc << 1);
  }
  return crc;
}

//--- IMA ADPCM。フレームごとに状態を送るので、1つ壊れても次から元に戻る ---
struct Adpcm {
  int32_t pred = 0;
  int32_t index = 0;

  int16_t decode(uint8_t code) {
    static const int16_t STEP[89] = {
      7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
      107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
      876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
      4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
      22385, 24623, 27086, 29794, 32767 };
    static const int8_t NEXT[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
    const int32_t step = STEP[index];
    const int32_t diff = ((2 * (code & 7) + 1) * step) >> 3;
    pred += (code & 8) ? -diff : diff;
    if (pred > 32767) pred = 32767;
    if (pred < -32768) pred = -32768;
    index += NEXT[code & 7];
    if (index < 0) index = 0;
    if (index > 88) index = 88;
    return (int16_t)pred;
  }

  //--- 復号したときに最も近くなる符号を選ぶ ---
  uint8_t encode(int16_t sample) {
    uint8_t best = 0;
    int32_t bestError = INT32_MAX;
    for (uint8_t code = 0; code < 16; code++) {
      Adpcm trial = *this;
      int32_t error = trial.decode(code) - sample;
      if (error < 0) error = -error;
      if (error < bestError) { bestError = error; best = code; }
    }
    decode(best);
    return best;
  }
};

}  // namespace d1link
