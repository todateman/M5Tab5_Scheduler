// M5Stack Tab5（ESP32-P4）
#pragma once

#include <Arduino.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <SD_MMC.h>
#include <Wire.h>
#include <ArtronShop_RX8130CE.h>
#include <KoyoriNanoM5.h>

namespace board {

constexpr int SCREEN_WIDTH  = 1280;
constexpr int SCREEN_HEIGHT = 720;
constexpr bool HAS_RTC = true;
constexpr uint8_t SPEAKER_VOLUME = 128;   // 0〜255

constexpr const char* SCHEDULE_FILE     = "/schedule.csv";
constexpr const char* READINGS_FILE     = "/readings.csv";   // 読み上げ用の読み仮名
constexpr const char* AP_NAME           = "M5Tab5_Setup";
constexpr const char* BOOT_TITLE        = "Tab5 スケジュール";
constexpr const char* CLOCK_NAME        = "RTC";
constexpr const char* CLOCK_FAIL_DETAIL = "RX8130CEが見つかりません";
constexpr const char* CLOCK_FALLBACK    = "RTC時刻を使用";
constexpr const char* NTP_OK_DETAIL     = "RTC更新済み";
constexpr const char* STANDALONE_DESC   = "内蔵RTCの時刻で起動";
constexpr const char* TIME_OK_LABEL     = "確定して RTC に保存";

static ArtronShop_RX8130CE rtc(&Wire1);
static bool rtcFound = false;
static bool sdMounted = false;

//==================== 画面・タッチ ====================
static void begin(uint32_t bgColor) {
  auto cfg = M5.config();
  M5.begin(cfg);

  M5.Display.setRotation(3);  // 横向き
  M5.Display.fillScreen(bgColor);
}

static void update() { M5.update(); }

static auto touch() { return M5.Touch.getDetail(); }

//--- 指定矩形だけを転送（1回の書き込みトランザクションにまとめる）---
static void push(M5Canvas& canvas, int x, int y, int w, int h) {
  M5.Display.startWrite();
  M5.Display.setClipRect(x, y, w, h);
  canvas.pushSprite(&M5.Display, 0, 0);
  M5.Display.clearClipRect();
  M5.Display.endWrite();
}

static void* createPng(M5Canvas&, size_t* len) {
  return M5.Display.createPng(len, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
}

//==================== 時計（RX8130CE）====================
static bool clockBegin() {
  // SDA=31, SCL=32 (Wire1=I2C1, Wire0はタッチコントローラー用に確保)
  Wire1.begin(31, 32);
  rtcFound = rtc.begin();
  return rtcFound;
}

static bool clockGet(struct tm* t) { return rtc.getTime(t); }
static bool clockSet(const struct tm& t) { return rtc.setTime(t); }

//--- 時刻設定画面の初期値 ---
static void clockInitial(struct tm* t) {
  if (rtcFound) {
    rtc.getTime(t);
  } else {
    t->tm_year = 2025 - 1900;
    t->tm_mon  = 5;
    t->tm_mday = 1;
  }
}

//==================== ストレージ（SD_MMC）====================
static bool storageBegin() {
  Serial.println("SD_MMCでSDカード初期化開始...");

  if (!SD_MMC.begin("/sdcard", true)) {  // true = 1-bit mode
    Serial.println("SD_MMC 1ビットモード失敗");

    // 4ビットモードで再試行
    if (!SD_MMC.begin("/sdcard", false)) {  // false = 4-bit mode
      Serial.println("SD_MMC 4ビットモード失敗");
      return false;
    } else {
      Serial.println("SD_MMC 4ビットモード成功");
    }
  } else {
    Serial.println("SD_MMC 1ビットモード成功");
  }

  uint8_t cardType = SD_MMC.cardType();
  if (cardType == CARD_NONE) {
    Serial.println("SDカードが挿入されていません");
    return false;
  }

  sdMounted = true;
  Serial.print("SDカードタイプ: ");
  if (cardType == CARD_MMC) {
    Serial.println("MMC");
  } else if (cardType == CARD_SD) {
    Serial.println("SDSC");
  } else if (cardType == CARD_SDHC) {
    Serial.println("SDHC");
  } else {
    Serial.println("UNKNOWN");
  }

  uint64_t cardSize = SD_MMC.cardSize() / (1024 * 1024);
  Serial.println("SDカードサイズ: " + String(cardSize) + "MB");
  return true;
}

static bool storageCached() { return false; }
static String storageDetail() { return sdMounted ? "OK" : "初期化失敗"; }

static bool readFile(const char* path, String& out) {
  File file = SD_MMC.open(path);
  if (!file) return false;
  while (file.available()) {
    out += (char)file.read();
  }
  file.close();
  return true;
}

static bool readCsv(String& out) { return readFile(SCHEDULE_FILE, out); }

//==================== スピーカー ====================
static KoyoriNanoM5 speaker;

//--- I2C を使うため、clockBegin（Wire1）より前に呼ぶ ---
static bool speakerBegin() {
  if (!speaker.begin(false)) return false;
  M5.Speaker.setVolume(SPEAKER_VOLUME);
  return true;
}

static bool speakerCheck() { return true; }
static void speakerChime() {}   // 声だけで十分聞こえるため鳴らさない

//==================== Wi-Fi ====================
static void wifiPrepare() {
  // M5Tab5のWiFi (ESP32-C6) はSDIO2に接続されているためピン指定が必須
  // CLK=12, CMD=13, D0=11, D1=10, D2=9, D3=8, RST=15
  WiFi.setPins(12, 13, 11, 10, 9, 8, 15);
}

}  // namespace board
