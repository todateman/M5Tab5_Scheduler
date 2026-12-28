// SenseCAP Indicator D1 のボード層の代わり（PC 用）。
// 時計は sim::rtc_base、SD は sim::sd_root、タッチは sim::tap() で動く。
#pragma once

#include "Arduino.h"
#include "M5Unified.h"
#include "SD_MMC.h"
#include <KoyoriNano.h>
#include "../../../src/board/d1_config.h"
#include "../../../src/board/d1_voice.h"

namespace sim {
  inline std::vector<int16_t> pcm;            // 直前の1文について、ブザーに出る波形（モノラル）
  constexpr uint32_t PCM_RATE = d1link::VOICE_RATE;
}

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
static bool readFile(const char* path, String& out) {
  File f = SD_MMC.open(path);
  if (!f) return false;
  while (f.available()) out += (char)f.read();
  f.close();
  return true;
}
static bool readCsv(String& out) { return readFile(SCHEDULE_FILE, out); }

//--- 実機と同じ加工と圧縮を通し、RP2040 での頭打ちまで再現する ---
class SimBuzzer : public KoyoriOutput {
  D1VoiceFx fx_;
  d1link::Adpcm codec_;
public:
  bool write(const int16_t* p, size_t n) override {
    if (sim::pcm.empty()) { fx_.reset(); codec_ = d1link::Adpcm(); }
    while (n--) fx_.push(*p++, [this](int16_t v) {
      d1link::Adpcm decoder = codec_;
      int out = decoder.decode(codec_.encode(v));
      out = std::max(-d1link::VOICE_FULL, std::min(d1link::VOICE_FULL, out));
      sim::pcm.push_back((int16_t)(out * 32767 / d1link::VOICE_FULL));
    });
    return true;
  }
};
static SimBuzzer speaker;
static bool speakerBegin() { return true; }
static bool speakerCheck() { return true; }
static void speakerChime() {}

static void wifiPrepare() {}

}  // namespace board
