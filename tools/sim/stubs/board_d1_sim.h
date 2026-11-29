// SenseCAP Indicator D1 のボード層の代わり（PC 用）。
// 時計は sim::rtc_base、SD は sim::sd_root、タッチは sim::tap() で動く。
#pragma once

#include "Arduino.h"
#include "M5Unified.h"
#include "SD_MMC.h"
#include "../../../src/board/d1_config.h"

namespace board {

static void begin(uint32_t bgColor) {
  M5.begin(M5.config());
  M5.Display.fillScreen(bgColor);
}
static void update() { M5.update(); }
static auto touch() { return M5.Touch.getDetail(); }
static void push(M5Canvas& canvas, int x, int y, int w, int h) {
  M5.Display.setClipRect(x, y, w, h);
  canvas.pushSprite(&M5.Display, 0, 0);
  M5.Display.clearClipRect();
}
static void* createPng(M5Canvas&, size_t* len) {
  return M5.Display.createPng(len, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
}

static bool clockBegin() { return true; }
static bool clockGet(struct tm* t) {
  time_t now = sim::rtc_now();
  localtime_r(&now, t);
  return t->tm_year + 1900 >= 2020;
}
static bool clockSet(struct tm t) {
  t.tm_isdst = -1;
  sim::rtc_base = mktime(&t) - sim::now_ms / 1000;
  return true;
}
static void clockInitial(struct tm* t) { clockGet(t); }

static bool storageBegin() { return true; }
static bool storageCached() { return false; }
static String storageDetail() { return "OK"; }
static bool readCsv(String& out) {
  File f = SD_MMC.open(SCHEDULE_FILE);
  if (!f) return false;
  while (f.available()) out += (char)f.read();
  f.close();
  return true;
}
static void wifiPrepare() {}

}  // namespace board
