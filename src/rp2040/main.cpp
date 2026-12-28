// SenseCAP Indicator D1 の RP2040 用ファームウェア。
// ESP32-S3 からの要求に応じて、microSD のファイルを UART で送り、読み上げの音声をブザーで鳴らす
// （プロトコルは include/d1_link.h）。
// SD カードへの書き込みは行わない。
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <vector>

#include "d1_link.h"
#include "voice.h"

constexpr int PIN_SD_SCK  = 10;
constexpr int PIN_SD_MOSI = 11;
constexpr int PIN_SD_MISO = 12;
constexpr int PIN_SD_CS   = 13;
constexpr int PIN_LINK_TX = 16;
constexpr int PIN_LINK_RX = 17;

static void sendError(const char* reason) {
  Serial1.printf("ERR %s\n", reason);
  Serial.printf("ERR %s\n", reason);
}

static bool mountSD() {
  // カードの差し替えに対応するため、要求のたびにマウントし直す。
  // 高速側で失敗したら Seeed のサンプルと同じ 1MHz で再試行する
  SD.end();
  if (SD.begin(PIN_SD_CS, 8000000, SPI1)) return true;
  SD.end();
  return SD.begin(PIN_SD_CS, 1000000, SPI1);
}

static void sendFile(const char* path) {
  if (!mountSD()) { sendError("NOSD"); return; }

  File f = SD.open(path, FILE_READ);
  if (!f || f.isDirectory()) { f.close(); SD.end(); sendError("NOFILE"); return; }

  size_t size = f.size();
  if (size > d1link::MAX_FILE) { f.close(); SD.end(); sendError("TOOBIG"); return; }

  std::vector<uint8_t> data(size);
  size_t got = 0;
  while (got < size) {
    int n = f.read(data.data() + got, size - got);
    if (n <= 0) break;
    got += n;
  }
  f.close();
  SD.end();
  if (got != size) { sendError("READ"); return; }

  uint32_t crc = d1link::crc32(0, data.data(), size);
  Serial1.printf("OK %u %08lx\n", (unsigned)size, (unsigned long)crc);
  Serial1.write(data.data(), size);
  Serial1.flush();
  Serial.printf("sent %s: %u bytes, crc %08lx\n", path, (unsigned)size, (unsigned long)crc);
}

static void handleLine(const String& line) {
  if (line.startsWith("GET /")) sendFile(line.c_str() + 4);
  else if (line == "VOICE?")    Serial1.print("VOICE 1\n");
  else if (line == "SAY 0")     voice::start(false);
  else if (line == "SAY 1")     voice::start(true);
}

void setup() {
  Serial.begin(115200);   // USB（デバッグ用。未接続でも動作する）

  Serial1.setTX(PIN_LINK_TX);
  Serial1.setRX(PIN_LINK_RX);
  Serial1.setFIFOSize(1024);
  Serial1.begin(d1link::BAUD);

  voice::begin();

  SPI1.setSCK(PIN_SD_SCK);
  SPI1.setTX(PIN_SD_MOSI);
  SPI1.setRX(PIN_SD_MISO);
}

//--- 1行たまったら処理する。長すぎる行（ノイズ）は改行まで読み捨てる ---
struct LineReader {
  String line;
  bool   overflow = false;
  void feed(char c) {
    if (c == '\n' || c == '\r') {
      if (!overflow && line.length() > 0) handleLine(line);
      line = "";
      overflow = false;
    } else if (line.length() >= d1link::MAX_LINE) {
      overflow = true;
    } else {
      line += c;
    }
  }
};

void loop() {
  static LineReader link, usb;
  while (Serial1.available()) {
    if (voice::active) voice::feed((uint8_t)Serial1.read());
    else               link.feed((char)Serial1.read());
  }
  if (voice::active) voice::update();
  while (Serial.available())  usb.feed((char)Serial.read());   // USB からも要求できる（動作確認用）
  delay(1);
}
