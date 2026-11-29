// SenseCAP Indicator D1 内の ESP32-S3 ⇔ RP2040 間 UART プロトコル。
// microSD は RP2040 側にしか配線されていないため、ESP32 が要求してファイルを受け取る。
//
//   要求: "GET <パス>\n"
//   応答: "OK <バイト数> <CRC32(16進8桁)>\n" ＋ 本体
//         "ERR NOSD\n"    カードがない・マウントできない
//         "ERR NOFILE\n"  ファイルがない
//         "ERR TOOBIG\n"  上限を超えている
//         "ERR READ\n"    読み取り中のエラー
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

}  // namespace d1link
