// Seeed SenseCAP Indicator D1（ESP32-S3 + RP2040）
//
// M5GFX はスプライトへの描画とフォントのためだけに使い、パネルは esp_lcd の RGB ドライバで直接駆動する
// （M5GFX に RGB パネルのドライバがないため）。
#pragma once

#include <Arduino.h>
#include <M5GFX.h>
#include <Wire.h>
#include <LittleFS.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_rgb.h>
#include <sys/time.h>

#include "d1_config.h"
#include "d1_st7701s.h"
#include "d1_link.h"
#include "d1_speaker.h"

namespace board {

//==================== ピン ====================
constexpr int PIN_I2C_SDA = 39, PIN_I2C_SCL = 40;
constexpr int PIN_LCD_SCK = 41, PIN_LCD_MOSI = 48;         // 初期化用 3線 SPI（CS はエキスパンダ）
constexpr int PIN_LCD_BL  = 45;
constexpr int PIN_LINK_TX = 19, PIN_LINK_RX = 20;          // RP2040 との UART

constexpr uint8_t ADDR_EXPANDER = 0x20;                    // TCA9535
constexpr uint8_t ADDR_TOUCH    = 0x48;                    // FT6336U
constexpr int EXP_LORA_CS = 0, EXP_LCD_CS = 4, EXP_LCD_RST = 5, EXP_TP_RST = 7, EXP_RP2040_RST = 8;

// ビルド済みライブラリの PSRAM は 80MHz（Seeed の標準ファームは 120MHz）。
// 18MHz だと Wi-Fi 使用時に余裕がないため下げている（16MHz ≒ 56fps）
constexpr uint32_t LCD_PCLK_HZ      = 16000000;
constexpr int      LCD_BOUNCE_LINES = 10;

static TwoWire& i2c = Wire;

//==================== IO エキスパンダ（TCA9535）====================
static uint16_t expOut = 0xFFFF;   // 出力レジスタの写し（リセット時の既定値は全 1）
static uint16_t expDir = 0xFFFF;   // 1 = 入力

static bool expWrite(uint8_t reg, uint16_t v) {
  i2c.beginTransmission(ADDR_EXPANDER);
  i2c.write(reg);
  i2c.write((uint8_t)(v & 0xFF));
  i2c.write((uint8_t)(v >> 8));
  return i2c.endTransmission() == 0;
}

static void expSet(int io, bool level) {
  expOut = level ? (expOut | (1u << io)) : (expOut & ~(1u << io));
  expWrite(0x02, expOut);
}

//--- 先にレベルを決めてから出力へ切り替える（RP2040 などに一瞬のリセットを与えない）---
static void expOutput(int io, bool level) {
  expSet(io, level);
  expDir &= ~(1u << io);
  expWrite(0x06, expDir);
}

//==================== LCD ====================
static esp_lcd_panel_handle_t panel = nullptr;
static uint16_t* frameBuffer = nullptr;
static bool backlightOn = false;

//--- 9bit SPI（先頭ビットが D/C）---
static void lcdWrite9(bool isData, uint8_t v) {
  uint16_t w = (isData ? 0x100 : 0) | v;
  for (int i = 8; i >= 0; i--) {
    digitalWrite(PIN_LCD_SCK, LOW);
    digitalWrite(PIN_LCD_MOSI, (w >> i) & 1);
    delayMicroseconds(2);
    digitalWrite(PIN_LCD_SCK, HIGH);
    delayMicroseconds(2);
  }
}

static void lcdSendInit() {
  pinMode(PIN_LCD_SCK, OUTPUT);
  pinMode(PIN_LCD_MOSI, OUTPUT);
  for (size_t i = 0; i < sizeof(ST7701S_INIT);) {
    uint8_t cmd = ST7701S_INIT[i++];
    uint8_t n   = ST7701S_INIT[i++];
    if (n == ST7701S_DELAY) {
      delay(ST7701S_INIT[i++]);
      continue;
    }
    expSet(EXP_LCD_CS, false);
    lcdWrite9(false, cmd);
    while (n--) lcdWrite9(true, ST7701S_INIT[i++]);
    expSet(EXP_LCD_CS, true);
  }
}

static bool lcdStartRgb() {
  esp_lcd_rgb_panel_config_t cfg = {};
  cfg.clk_src        = LCD_CLK_SRC_PLL160M;
  cfg.data_width     = 16;
  cfg.bits_per_pixel = 16;
  cfg.num_fbs        = 1;
  // PSRAM から直接 DMA すると Wi-Fi や Flash 書き込みと競合して表示がずれるため、内部 RAM を経由する
  cfg.bounce_buffer_size_px = SCREEN_WIDTH * LCD_BOUNCE_LINES;
  cfg.hsync_gpio_num = 16;
  cfg.vsync_gpio_num = 17;
  cfg.de_gpio_num    = 18;
  cfg.pclk_gpio_num  = 21;
  cfg.disp_gpio_num  = -1;
  const int data[16] = { 15, 14, 13, 12, 11,  10, 9, 8, 7, 6, 5,  4, 3, 2, 1, 0 };  // B0-4, G0-5, R0-4
  for (int i = 0; i < 16; i++) cfg.data_gpio_nums[i] = data[i];
  cfg.timings.pclk_hz           = LCD_PCLK_HZ;
  cfg.timings.h_res             = SCREEN_WIDTH;
  cfg.timings.v_res             = SCREEN_HEIGHT;
  cfg.timings.hsync_back_porch  = 50;
  cfg.timings.hsync_front_porch = 10;
  cfg.timings.hsync_pulse_width = 8;
  cfg.timings.vsync_back_porch  = 20;
  cfg.timings.vsync_front_porch = 10;
  cfg.timings.vsync_pulse_width = 8;
  cfg.flags.fb_in_psram = 1;

  void* fb = nullptr;
  if (esp_lcd_new_rgb_panel(&cfg, &panel) != ESP_OK) return false;
  if (esp_lcd_panel_reset(panel) != ESP_OK) return false;
  if (esp_lcd_panel_init(panel) != ESP_OK) return false;
  if (esp_lcd_rgb_panel_get_frame_buffer(panel, 1, &fb) != ESP_OK) return false;
  frameBuffer = (uint16_t*)fb;
  return true;
}

static void begin(uint32_t bgColor) {
  pinMode(PIN_LCD_BL, OUTPUT);
  digitalWrite(PIN_LCD_BL, LOW);

  i2c.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  i2c.setTimeOut(50);
  if (!expWrite(0x02, expOut)) Serial.println("IOエキスパンダ(0x20)が応答しません");

  expOutput(EXP_LORA_CS, true);       // D1L / D1Pro では SPI を共有する LoRa を非選択にしておく
  expOutput(EXP_LCD_CS, true);
  expOutput(EXP_RP2040_RST, true);    // RP2040 を動作させる
  expOutput(EXP_TP_RST, false);
  expOutput(EXP_LCD_RST, false);
  delay(10);
  expSet(EXP_TP_RST, true);
  expSet(EXP_LCD_RST, true);
  delay(120);

  lcdSendInit();
  if (!lcdStartRgb()) {
    Serial.println("LCD初期化失敗");
    return;
  }
  uint16_t c = lgfx::color565(bgColor >> 16, (bgColor >> 8) & 0xFF, bgColor & 0xFF);
  for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++) frameBuffer[i] = c;
}

//--- 指定矩形だけをフレームバッファへ転送 ---
static void push(M5Canvas& canvas, int x, int y, int w, int h) {
  const uint16_t* src = (const uint16_t*)canvas.getBuffer();
  if (src == nullptr || frameBuffer == nullptr) return;
  int x1 = std::max(x, 0), y1 = std::max(y, 0);
  int x2 = std::min(x + w, SCREEN_WIDTH), y2 = std::min(y + h, SCREEN_HEIGHT);
  for (int yy = y1; yy < y2; yy++) {
    const uint16_t* s = src + yy * SCREEN_WIDTH + x1;
    uint16_t*       d = frameBuffer + yy * SCREEN_WIDTH + x1;
    for (int n = x2 - x1; n > 0; n--) *d++ = __builtin_bswap16(*s++);   // スプライトはビッグエンディアン
  }
  if (!backlightOn) {
    digitalWrite(PIN_LCD_BL, HIGH);
    backlightOn = true;
  }
}

static void* createPng(M5Canvas& canvas, size_t* len) {
  return canvas.createPng(len, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
}

//==================== タッチ（FT6336U）====================
struct TouchState {
  int  x = 0, y = 0;
  bool pressed = false, began = false;
  bool wasPressed() const { return began; }
  bool isPressed() const { return pressed; }
};
static TouchState touchState;

static bool touchRead(int* x, int* y) {
  i2c.beginTransmission(ADDR_TOUCH);
  i2c.write(0x02);
  if (i2c.endTransmission(false) != 0) return false;
  uint8_t b[5];
  if (i2c.requestFrom(ADDR_TOUCH, (uint8_t)sizeof(b)) != sizeof(b)) return false;
  for (auto& v : b) v = i2c.read();
  int points = b[0] & 0x0F;
  if (points < 1 || points > 2) return false;
  int rawX = ((b[1] & 0x0F) << 8) | b[2];
  int rawY = ((b[3] & 0x0F) << 8) | b[4];
  if (rawX >= SCREEN_WIDTH || rawY >= SCREEN_HEIGHT) return false;
  // タッチパネルの座標系は画面に対して 180 度回転している
  *x = SCREEN_WIDTH  - 1 - rawX;
  *y = SCREEN_HEIGHT - 1 - rawY;
  return true;
}

static void update() {
  int x, y;
  bool down = touchRead(&x, &y);
  touchState.began   = down && !touchState.pressed;
  touchState.pressed = down;
  if (down) { touchState.x = x; touchState.y = y; }
#if defined(D1_TOUCH_LOG)   // build_flags に -DD1_TOUCH_LOG を足すと、押された座標をログに出す
  if (touchState.began) Serial.printf("[%lu] touch %d,%d\n", (unsigned long)millis(), x, y);
#endif
}

static TouchState touch() { return touchState; }

//==================== 時計（ESP32 の内部時計）====================
static bool clockBegin() { return true; }

static bool clockGet(struct tm* t) {
  time_t now = time(nullptr);
  localtime_r(&now, t);
  return t->tm_year + 1900 >= 2020;   // 未設定（1970年）なら false
}

static bool clockSet(const struct tm& t) {
  struct tm n = t;
  n.tm_isdst = -1;
  time_t ts = mktime(&n);
  if (ts == (time_t)-1) return false;
  struct timeval tv = { ts, 0 };
  return settimeofday(&tv, nullptr) == 0;
}

//--- 時刻設定画面の初期値。未設定ならビルド日時から始める ---
static void clockInitial(struct tm* t) {
  if (clockGet(t)) return;
  *t = {};
  char mon[4] = {};
  int day, year, h, m, s;
  sscanf(__DATE__, "%3s %d %d", mon, &day, &year);
  sscanf(__TIME__, "%d:%d:%d", &h, &m, &s);
  const char* names = "JanFebMarAprMayJunJulAugSepOctNovDec";
  const char* p = strstr(names, mon);
  t->tm_year = year - 1900;
  t->tm_mon  = p ? (p - names) / 3 : 0;
  t->tm_mday = day;
  t->tm_hour = h;
  t->tm_min  = m;
  t->tm_sec  = 0;
}

//==================== ストレージ（RP2040 経由の SD + LittleFS）====================
enum class Fetch { OK, NO_SD, NO_FILE, BAD, NO_REPLY };

constexpr const char* CACHE_TMP = "/cache.tmp";   // 内蔵フラッシュにも SD と同じ名前で保存する

static String csvData;
static bool   csvCached = false;
static Fetch  fetchResult = Fetch::NO_REPLY;

static bool linkReadLine(String& line, uint32_t timeoutMs) {
  line = "";
  uint32_t start = millis();
  while (millis() - start < timeoutMs) {
    while (Serial2.available()) {
      char c = (char)Serial2.read();
      if (c == '\n') return true;
      if (line.length() < d1link::MAX_LINE) line += c;
    }
    delay(1);
  }
  return false;
}

static Fetch linkFetch(const char* path, String& out) {
  while (Serial2.available()) Serial2.read();
  Serial2.printf("\nGET %s\n", path);   // 先頭の改行は、相手に残っている途中の行を捨てさせるため

  String line;
  // SD がないとマウントの再試行に時間がかかるので長めに待つ。
  // 出荷時ファームのセンサーデータなど、関係のない行は読み飛ばす
  uint32_t start = millis();
  size_t size = 0;
  unsigned long crc = 0;
  while (true) {
    uint32_t elapsed = millis() - start;
    if (elapsed >= 5000 || !linkReadLine(line, 5000 - elapsed)) return Fetch::NO_REPLY;
    if (line == "ERR NOSD")   return Fetch::NO_SD;
    if (line == "ERR NOFILE") return Fetch::NO_FILE;
    if (line.startsWith("ERR ")) return Fetch::BAD;
    unsigned n;
    if (sscanf(line.c_str(), "OK %u %lx", &n, &crc) == 2) { size = n; break; }
  }
  if (size > d1link::MAX_FILE) return Fetch::BAD;

  std::vector<uint8_t> data(size);
  size_t got = 0;
  uint32_t last = millis();
  while (got < size) {
    size_t n = Serial2.available() ? Serial2.read(data.data() + got, size - got) : 0;
    if (n > 0) { got += n; last = millis(); }
    else if (millis() - last > 500) return Fetch::BAD;
    else delay(1);
  }
  if (d1link::crc32(0, data.data(), size) != crc) return Fetch::BAD;
  out = "";
  return out.concat((const char*)data.data(), size) ? Fetch::OK : Fetch::BAD;
}

//--- 予定として読める行が1つでもあるか（壊れた・空のファイルで保存分を潰さないため）---
static bool csvLooksValid(const String& s) {
  for (int pos = 0; pos >= 0 && pos < (int)s.length();) {
    int y, v[9];
    if (sscanf(s.c_str() + pos, "%d/%d/%d %d:%d,%d/%d/%d %d:%d,", &y, &v[0], &v[1], &v[2], &v[3],
               &v[4], &v[5], &v[6], &v[7], &v[8]) == 10) return true;
    pos = s.indexOf('\n', pos);
    if (pos >= 0) pos++;
  }
  return false;
}

static String cacheRead(const char* path) {
  String s;
  if (LittleFS.exists(path)) {
    File f = LittleFS.open(path, "r");
    if (f) { s = f.readString(); f.close(); }
  }
  return s;
}

//--- 途中で電源が切れても前回分が残るよう、一時ファイルに書いてから置き換える ---
static bool cacheWrite(const char* path, const String& s) {
  File f = LittleFS.open(CACHE_TMP, "w");
  if (!f) return false;
  bool ok = f.print(s) == s.length();
  f.close();
  return ok && LittleFS.rename(CACHE_TMP, path);
}

static bool storageBegin() {
  bool fs = LittleFS.begin(true);
  if (!fs) Serial.println("LittleFSを初期化できません（SDの内容は保存されません）");

  Serial2.setRxBufferSize(4096);
  Serial2.begin(d1link::BAUD, SERIAL_8N1, PIN_LINK_RX, PIN_LINK_TX);

  String csv;
  for (int i = 0; i < 3; i++) {
    fetchResult = linkFetch(SCHEDULE_FILE, csv);
    // 電源投入直後はカードやRP2040の準備が間に合わないことがあるので、成功するまで試す
    if (fetchResult == Fetch::OK || fetchResult == Fetch::NO_FILE) break;
    if (fetchResult == Fetch::NO_REPLY && i >= 1) break;   // 1回で5秒待つので2回まで
    delay(200);
  }
  Serial.printf("RP2040経由のSD読み込み: %s\n",
                fetchResult == Fetch::OK      ? "成功"
              : fetchResult == Fetch::NO_SD   ? "SDカードなし"
              : fetchResult == Fetch::NO_FILE ? "schedule.csvなし"
              : fetchResult == Fetch::BAD     ? "転送エラー" : "応答なし");

  String saved = fs ? cacheRead(SCHEDULE_FILE) : String();
  if (fetchResult == Fetch::OK && csvLooksValid(csv)) {
    csvData = csv;
    if (!fs || csv == saved) {
      Serial.println("内蔵保存: 変更なし");
    } else {
      Serial.println(cacheWrite(SCHEDULE_FILE, csv) ? "内蔵保存: 更新しました" : "内蔵保存: 書き込みに失敗しました");
    }
    return true;
  }
  if (csvLooksValid(saved)) {
    Serial.println("内蔵保存のスケジュールを使用します");
    csvData = saved;
    csvCached = true;
    return true;
  }
  // カードは読めたがスケジュールがない場合は、SD の異常ではなく「予定なし」として扱う
  if (fetchResult == Fetch::OK) csvData = csv;
  return fetchResult == Fetch::OK || fetchResult == Fetch::NO_FILE;
}

static bool storageCached() { return csvCached; }

static String storageDetail() {
  if (csvCached) return "内蔵保存を使用";
  switch (fetchResult) {
    case Fetch::OK:
    case Fetch::NO_FILE:  return "OK";
    case Fetch::NO_SD:    return "カードなし";
    case Fetch::BAD:      return "転送エラー";
    case Fetch::NO_REPLY: return "RP2040応答なし";
  }
  return "";
}

static bool readCsv(String& out) {
  if (!csvLooksValid(csvData)) return false;
  out = csvData;
  return true;
}

//--- SD から読めなければ、前回読めたときの内容を使う ---
static bool readFile(const char* path, String& out) {
  const String saved = cacheRead(path);
  String text;
  const bool sdReadable = fetchResult == Fetch::OK || fetchResult == Fetch::NO_FILE;
  if (sdReadable && linkFetch(path, text) == Fetch::OK && text.length() > 0) {
    if (text != saved) cacheWrite(path, text);
    out = text;
    return true;
  }
  out = saved;
  return saved.length() > 0;
}

//==================== スピーカー（RP2040 のブザー）====================
static D1Speaker speaker;

static bool speakerBegin() { return true; }   // UART は storageBegin で開く
static void speakerChime() { speaker.chime(); }

//--- RP2040 のファームウェアが音声に対応しているか（storageBegin の後に呼ぶ）---
static bool speakerCheck() {
  if (fetchResult == Fetch::NO_REPLY) return false;
  for (int i = 0; i < 3; i++) {
    while (Serial2.available()) Serial2.read();
    Serial2.print("\nVOICE?\n");
    String line;
    for (uint32_t start = millis(); millis() - start < 300;) {
      if (linkReadLine(line, 100) && line == "VOICE 1") return true;
    }
  }
  Serial.println("RP2040 のファームウェアが音声に対応していません（sensecap-d1-rp2040 を書き込んでください）");
  return false;
}

//==================== Wi-Fi ====================
static void wifiPrepare() {}   // ESP32-S3 内蔵のため設定不要

}  // namespace board
