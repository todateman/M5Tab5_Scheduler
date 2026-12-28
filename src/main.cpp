#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <CSV_Parser.h>
#include <esp_sntp.h>
#include <algorithm>
#include <vector>

#include "board/board.h"   // 機種依存部（画面・タッチ・時計・ストレージ・Wi-Fi のピン）

//==================== 定数・マクロ ====================
bool rtc_ok = false;
bool sdcard_ok = false;
bool wifi_ok = false;
bool standalone_mode = false;
int future_scroll_offset = 0;
int future_max_offset    = 0;

using board::SCREEN_WIDTH;
using board::SCREEN_HEIGHT;

// 全画面のオフスクリーンバッファ。描画はすべてここへ行い、変更した矩形だけを pushArea() で転送する。
// どちらの機種も PSRAM 上のフレームバッファを表示回路が常時読み出しているため、
// ディスプレイへの細切れの直接描画は帯域を圧迫して画面全体の色化けを起こす。
M5Canvas canvas;

struct Schedule {
  time_t start;
  time_t stop;
  String action;
};
std::vector<Schedule> schedules;

//--- シリアル時刻設定用のバッファ ---
String serialBuffer = "";
bool   serialTimeSet = false;   // シリアルで時刻が設定された

void handleSerialTimeSet();

//==================== テーマ ====================
// uint32_t の色は RGB888 として扱われる
constexpr uint32_t C_BG        = 0xF1F5F9;
constexpr uint32_t C_CARD      = 0xFFFFFF;
constexpr uint32_t C_BORDER    = 0xE2E8F0;
constexpr uint32_t C_SHADOW    = 0xDCE3EB;
constexpr uint32_t C_TEXT      = 0x0F172A;
constexpr uint32_t C_SUB       = 0x64748B;
constexpr uint32_t C_MUTED     = 0xCBD5E1;
constexpr uint32_t C_ACCENT    = 0x2563EB;
constexpr uint32_t C_ACCENT_DK = 0x1D4ED8;
constexpr uint32_t C_ACCENT_BG = 0xEFF6FF;
constexpr uint32_t C_LIVE      = 0x16A34A;
constexpr uint32_t C_LIVE_BG   = 0xF0FDF4;
constexpr uint32_t C_WARN      = 0xD97706;
constexpr uint32_t C_ERR       = 0xDC2626;
constexpr uint32_t C_WHITE     = 0xFFFFFF;

const lgfx::IFont* const F_JP24 = &fonts::lgfxJapanGothicP_24;
const lgfx::IFont* const F_JP28 = &fonts::lgfxJapanGothicP_28;
const lgfx::IFont* const F_JP32 = &fonts::lgfxJapanGothicP_32;
const lgfx::IFont* const F_JP40 = &fonts::lgfxJapanGothicP_40;
const lgfx::IFont* const F_NUM  = &fonts::DejaVu72;   // 数字の高さ 52px

using Datum = lgfx::textdatum::textdatum_t;

struct Rect {
  int x, y, w, h;
  bool contains(int px, int py, int pad = 0) const {
    return px >= x - pad && px < x + w + pad && py >= y - pad && py < y + h + pad;
  }
};

const int CARD_RADIUS = 20;
const int CARD_SHADOW = 4;   // カードの影の分だけ下に広げて消去・転送する

const char* const WDAY_JA[] = { "日", "月", "火", "水", "木", "金", "土" };

//==================== 描画ヘルパー ====================
//--- 指定矩形だけをディスプレイへ転送 ---
static void pushArea(int x, int y, int w, int h) {
  board::push(canvas, x, y, w, h);
}

static void pushCardArea(const Rect& r) {
  pushArea(r.x, r.y, r.w, r.h + CARD_SHADOW);
}

static void clearCardArea(const Rect& r) {
  canvas.fillRect(r.x, r.y, r.w, r.h + CARD_SHADOW, C_BG);
}

static int drawText(const String& s, int x, int y, const lgfx::IFont* font, uint32_t color,
                    Datum datum, float size = 1.0f) {
  canvas.setFont(font);
  canvas.setTextSize(size);
  canvas.setTextColor(color);
  canvas.setTextDatum(datum);
  return canvas.drawString(s.c_str(), x, y);
}

//--- 幅に収まらない文字列を UTF-8 文字単位で削って「…」を付ける ---
static String fitText(const String& s, int maxW, const lgfx::IFont* font, float size = 1.0f) {
  canvas.setFont(font);
  canvas.setTextSize(size);
  if (canvas.textWidth(s) <= maxW) return s;
  String t = s;
  while (t.length() > 0) {
    int i = t.length() - 1;
    while (i > 0 && ((uint8_t)t[i] & 0xC0) == 0x80) i--;
    t.remove(i);
    String c = t + "…";
    if (canvas.textWidth(c) <= maxW) return c;
  }
  return String("…");
}

static void drawCard(const Rect& r, uint32_t fill = C_CARD, uint32_t border = C_BORDER, int bw = 1) {
  canvas.fillSmoothRoundRect(r.x, r.y + 2, r.w, r.h, CARD_RADIUS, C_SHADOW);
  canvas.fillSmoothRoundRect(r.x, r.y, r.w, r.h, CARD_RADIUS, border);
  canvas.fillSmoothRoundRect(r.x + bw, r.y + bw, r.w - bw * 2, r.h - bw * 2, CARD_RADIUS - bw, fill);
}

static void drawPillButton(const Rect& b, const String& label, uint32_t fill, uint32_t fg,
                           const lgfx::IFont* font, uint32_t border) {
  int rad = b.h / 2;
  canvas.fillSmoothRoundRect(b.x, b.y, b.w, b.h, rad, border);
  canvas.fillSmoothRoundRect(b.x + 1, b.y + 1, b.w - 2, b.h - 2, rad - 1, fill);
  if (label.length() > 0) {
    drawText(label, b.x + b.w / 2, b.y + b.h / 2, font, fg, Datum::middle_center);
  }
}

static void drawProgress(int x, int y, int w, int h, float p, uint32_t color) {
  p = constrain(p, 0.0f, 1.0f);
  canvas.fillSmoothRoundRect(x, y, w, h, h / 2, C_BORDER);
  canvas.fillSmoothRoundRect(x, y, std::max(h, (int)(w * p)), h, h / 2, color);
}

static void drawAlertIcon(int cx, int cy, int r, uint32_t color) {
  canvas.fillSmoothCircle(cx, cy, r, color);
  int bw = std::max(4, r / 5);
  canvas.fillSmoothRoundRect(cx - bw / 2, cy - r * 3 / 5, bw, r * 3 / 4, bw / 2, C_WHITE);
  canvas.fillSmoothCircle(cx, cy + r / 2, std::max(2, bw / 2 + 1), C_WHITE);
}

static void drawArrowButton(const Rect& b, bool up, bool enabled) {
  int cx = b.x + b.w / 2, cy = b.y + b.h / 2;
  canvas.fillSmoothCircle(cx, cy, b.w / 2, enabled ? C_ACCENT : C_BORDER);
  uint32_t c = enabled ? C_WHITE : C_MUTED;
  int d = up ? -1 : 1;
  canvas.drawWideLine(cx - 10, cy - 5 * d, cx, cy + 5 * d, 2.5f, c);
  canvas.drawWideLine(cx, cy + 5 * d, cx + 10, cy - 5 * d, 2.5f, c);
}

//==================== 時刻フォーマット ====================
//--- 時刻表示用フォーマット ---
String formatDateTime(struct tm &t) {
  char buffer[32];
  sprintf(buffer, "%04d/%02d/%02d %02d:%02d:%02d",
    t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
    t.tm_hour, t.tm_min, t.tm_sec);
  return String(buffer);
}

//--- "YYYY/M/D H:MM" → time_t ---
time_t parseDateTime(const String& dt) {
  int y, M, d, h, m;
  sscanf(dt.c_str(), "%d/%d/%d %d:%d", &y, &M, &d, &h, &m);
  struct tm t = {};
  t.tm_year = y - 1900;
  t.tm_mon  = M - 1;
  t.tm_mday = d;
  t.tm_hour = h;
  t.tm_min  = m;
  t.tm_sec  = 0;
  return mktime(&t);
}

static struct tm toLocal(time_t t) {
  struct tm tm;
  localtime_r(&t, &tm);
  return tm;
}

static String formatHM(time_t t) {
  struct tm tm = toLocal(t);
  char buf[8];
  snprintf(buf, sizeof(buf), "%02d:%02d", tm.tm_hour, tm.tm_min);
  return String(buf);
}

static String formatRange(const Schedule& s) {
  return formatHM(s.start) + "～" + formatHM(s.stop);
}

static String formatMonthDay(time_t t) {
  struct tm tm = toLocal(t);
  char buf[24];
  snprintf(buf, sizeof(buf), "%d/%d(%s)", tm.tm_mon + 1, tm.tm_mday, WDAY_JA[tm.tm_wday]);
  return String(buf);
}

static bool isSameDay(time_t a, time_t b) {
  struct tm ta = toLocal(a), tb = toLocal(b);
  return ta.tm_year == tb.tm_year && ta.tm_yday == tb.tm_yday;
}

//--- 残り時間などの表示（分単位で切り上げ）---
static String formatDuration(time_t sec) {
  long m = (sec + 59) / 60;
  if (m >= 24 * 60) {
    long h = (m % (24 * 60)) / 60;
    return String(m / (24 * 60)) + "日" + (h ? String(h) + "時間" : String(""));
  }
  if (m >= 60) {
    return String(m / 60) + "時間" + (m % 60 ? String(m % 60) + "分" : String(""));
  }
  return String(m) + "分";
}

//--- RTC時刻が有効（2020年以降）かチェック ---
bool isRTCTimeValid() {
  if (!rtc_ok) return false;
  struct tm t;
  if (!board::clockGet(&t)) return false;
  return (t.tm_year + 1900) >= 2020;
}

//==================== 起動画面 ====================
enum BootState : uint8_t { BOOT_PENDING, BOOT_RUNNING, BOOT_OK, BOOT_WARN, BOOT_FAIL, BOOT_SKIP };
enum BootStep  : uint8_t { STEP_RTC, STEP_WIFI, STEP_NTP, STEP_SD, STEP_SCHEDULE, STEP_COUNT };

const char* const BOOT_LABELS[STEP_COUNT] = { board::CLOCK_NAME, "Wi-Fi", "NTP時刻同期", "SDカード", "スケジュール" };
BootState bootStates[STEP_COUNT] = {};
String    bootDetails[STEP_COUNT];
String    bootHint = "";

static void drawStatusIcon(int cx, int cy, BootState st) {
  const int r = 14;
  switch (st) {
    case BOOT_PENDING:
      canvas.fillSmoothCircle(cx, cy, r, C_BORDER);
      canvas.fillSmoothCircle(cx, cy, r - 3, C_CARD);
      break;
    case BOOT_RUNNING:
      canvas.fillSmoothCircle(cx, cy, r, C_ACCENT);
      canvas.fillSmoothCircle(cx, cy, r - 3, C_CARD);
      canvas.fillSmoothCircle(cx, cy, 5, C_ACCENT);
      break;
    case BOOT_OK:
      canvas.fillSmoothCircle(cx, cy, r, C_LIVE);
      canvas.drawWideLine(cx - 6, cy, cx - 2, cy + 5, 2.0f, C_WHITE);
      canvas.drawWideLine(cx - 2, cy + 5, cx + 6, cy - 5, 2.0f, C_WHITE);
      break;
    case BOOT_WARN:
      drawAlertIcon(cx, cy, r, C_WARN);
      break;
    case BOOT_FAIL:
      canvas.fillSmoothCircle(cx, cy, r, C_ERR);
      canvas.drawWideLine(cx - 5, cy - 5, cx + 5, cy + 5, 2.0f, C_WHITE);
      canvas.drawWideLine(cx - 5, cy + 5, cx + 5, cy - 5, 2.0f, C_WHITE);
      break;
    case BOOT_SKIP:
      canvas.fillSmoothCircle(cx, cy, r, C_MUTED);
      canvas.drawWideLine(cx - 6, cy, cx + 6, cy, 2.0f, C_WHITE);
      break;
  }
}

static void drawWifiIcon(int cx, int cy, uint32_t c) {
  int by = cy + 20;
  canvas.fillArc(cx, by, 36, 44, 225, 315, c);
  canvas.fillArc(cx, by, 20, 28, 225, 315, c);
  canvas.fillSmoothCircle(cx, by - 2, 6, c);
}

static void drawClockIcon(int cx, int cy, uint32_t c, uint32_t bg) {
  canvas.fillSmoothCircle(cx, cy, 32, c);
  canvas.fillSmoothCircle(cx, cy, 26, bg);
  canvas.drawWideLine(cx, cy, cx, cy - 16, 3.0f, c);
  canvas.drawWideLine(cx, cy, cx + 12, cy + 6, 3.0f, c);
}

static void drawStepButton(const Rect& b, bool plus, bool pressed) {
  uint32_t fill = pressed ? C_ACCENT : C_BG;
  uint32_t fg   = pressed ? C_WHITE : C_TEXT;
  drawPillButton(b, "", fill, fg, F_JP24, pressed ? C_ACCENT : C_BORDER);
  int cx = b.x + b.w / 2, cy = b.y + b.h / 2;
  canvas.drawWideLine(cx - 14, cy, cx + 14, cy, 2.5f, fg);
  if (plus) canvas.drawWideLine(cx, cy - 14, cx, cy + 14, 2.5f, fg);
}

//==================== 読み上げ ====================
#include "speech.h"

static void drawVoiceButton(const Rect& b, const lgfx::IFont* font) {
  if (!speechReady)  drawPillButton(b, "読み上げ NG", C_CARD, C_ERR, font, C_ERR);
  else if (speechOn) drawPillButton(b, "読み上げ ON", C_ACCENT_BG, C_ACCENT, font, C_ACCENT);
  else               drawPillButton(b, "読み上げ OFF", C_CARD, C_SUB, font, C_BORDER);
}

//==================== 画面レイアウト（機種別）====================
#if defined(BOARD_SENSECAP_D1)
#include "ui/ui_480x480.h"
#else
#include "ui/ui_1280x720.h"
#endif

static void showBootScreen() {
  canvas.fillScreen(C_BG);
  renderBootCard();
  pushArea(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
}

static void bootStep(BootStep step, BootState st, const String& detail = "") {
  bootStates[step]  = st;
  bootDetails[step] = detail;
  renderBootCard();
  pushCardArea(R_BOOT);
}

//==================== 起動モード選択画面 ====================
//--- 起動モード選択画面（5秒でスタンドアロンへ自動移行）---
void showModeSelectionScreen() {
  const uint32_t TIMEOUT_MS = 5000;

  renderModeScreen(TIMEOUT_MS);
  pushArea(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);

  uint32_t start = millis(), lastDraw = start;
  while (millis() - start < TIMEOUT_MS) {
    handleSerialTimeSet();
    board::update();
    auto td = board::touch();
    if (td.wasPressed()) {
      bool wifi = R_MODE_WIFI.contains(td.x, td.y);
      if (wifi || R_MODE_SA.contains(td.x, td.y)) {
        const Rect& r = wifi ? R_MODE_WIFI : R_MODE_SA;
        renderModeCard(wifi, true);
        pushCardArea(r);
        standalone_mode = !wifi;
        delay(300);
        return;
      }
    }
    if (millis() - lastDraw >= 100) {
      lastDraw = millis();
      renderModeCountdown(TIMEOUT_MS - std::min<uint32_t>(TIMEOUT_MS, lastDraw - start), TIMEOUT_MS);
      pushArea(R_MODE_COUNT.x, R_MODE_COUNT.y, R_MODE_COUNT.w, R_MODE_COUNT.h);
    }
    delay(10);
  }
  standalone_mode = true;  // タイムアウト → スタンドアロン
}

//==================== 時刻設定画面 ====================
//--- タッチ操作による時刻設定画面 ---
void showTimeSetScreen() {
  struct tm t = {};
  board::clockInitial(&t);

  const char* labels[] = { "年", "月", "日", "時", "分", "秒" };
  int* fields[] = { &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec };
  int mins[]    = { 100, 0, 1, 0, 0, 0 };
  int maxs[]    = { 200, 11, 31, 23, 59, 59 };

  auto renderStepper = [&](int i, int pressed) {
    int value = (i == 0) ? *fields[i] + 1900 : (i == 1) ? *fields[i] + 1 : *fields[i];
    renderTimeSetField(i, labels[i], value, pressed);
  };

  auto refresh = [&](int i, int pressed) {
    renderStepper(i, pressed);
    renderTimeSetPreview(t);
    pushCardArea(tsCard(i));
    pushArea(R_TS_PREVIEW.x, R_TS_PREVIEW.y, R_TS_PREVIEW.w, R_TS_PREVIEW.h);
  };

  auto step = [&](int i, int dir) -> bool {
    if (dir < 0 && *fields[i] > mins[i]) { (*fields[i])--; return true; }
    if (dir > 0 && *fields[i] < maxs[i]) { (*fields[i])++; return true; }
    return false;
  };

  canvas.fillScreen(C_BG);
  renderTimeSetTitle();
  renderTimeSetPreview(t);
  for (int i = 0; i < 6; i++) renderStepper(i, -1);
  renderTimeSetBack(false);
  renderTimeSetOk(false);
  pushArea(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);

  // ボタン長押しで連続増減
  int heldField = -1, heldDir = 0;
  uint32_t holdStart = 0, lastRepeat = 0;

  serialTimeSet = false;
  while (true) {
    handleSerialTimeSet();
    // RTC のない機種は起動時に必ずこの画面で待つため、シリアルで設定されたら閉じる
    // （開いたまま確定すると、画面に残った古い値で上書きしてしまう）
    if (!board::HAS_RTC && serialTimeSet) break;
    board::update();
    auto td = board::touch();

    if (td.wasPressed()) {
      // 保存せずに戻る
      if (BTN_TS_BACK.contains(td.x, td.y)) {
        renderTimeSetBack(true);
        pushArea(BTN_TS_BACK.x, BTN_TS_BACK.y, BTN_TS_BACK.w, BTN_TS_BACK.h);
        Serial.println("時刻設定をキャンセルしました");
        delay(200);
        break;
      }
      if (BTN_TS_OK.contains(td.x, td.y)) {
        renderTimeSetOk(true);
        pushArea(BTN_TS_OK.x, BTN_TS_OK.y, BTN_TS_OK.w, BTN_TS_OK.h);

        t.tm_isdst = -1;
        if (rtc_ok) {
          board::clockSet(t);
          Serial.println(String(board::HAS_RTC ? "RTC" : "") + "時刻を設定しました: " + formatDateTime(t));
        }
        time_t ts = mktime(&t);
        struct timeval tv = { ts, 0 };
        settimeofday(&tv, nullptr);
        delay(200);
        break;
      }
      for (int i = 0; i < 6; i++) {
        int dir = tsMinus(i).contains(td.x, td.y, TS_BTN_PAD) ? -1
                : tsPlus(i).contains(td.x, td.y, TS_BTN_PAD)  ?  1 : 0;
        if (dir != 0) {
          step(i, dir);
          heldField = i;
          heldDir   = dir;
          holdStart = lastRepeat = millis();
          refresh(i, dir < 0 ? 0 : 1);
          break;
        }
      }
    } else if (heldField >= 0) {
      if (td.isPressed()) {
        uint32_t now = millis();
        if (now - holdStart >= 500 && now - lastRepeat >= 100) {
          lastRepeat = now;
          if (step(heldField, heldDir)) refresh(heldField, heldDir < 0 ? 0 : 1);
        }
      } else {
        renderStepper(heldField, -1);
        pushCardArea(tsCard(heldField));
        heldField = -1;
      }
    }
    delay(15);
  }
}

//==================== 初期化処理 ====================
//--- RTCの初期化 ---
void initRTC() {
  Serial.println(String(board::CLOCK_NAME) + "の初期化開始...");

  if (!board::clockBegin()) {
    Serial.println(String("時計の初期化失敗 - ") + board::CLOCK_FAIL_DETAIL);
    rtc_ok = false;
    return;
  }

  rtc_ok = true;
  Serial.println(String(board::CLOCK_NAME) + "の初期化成功");

  // 現在のRTC時刻を表示
  struct tm t;
  if (board::clockGet(&t)) {
    Serial.println("現在の時刻: " + formatDateTime(t));
  } else {
    Serial.println("時刻が未設定か、取得できません");
  }

  Serial.println("シリアルで時刻設定: YYYY/MM/DD HH:MM:SS");
}

//--- 表示中の画面を PNG にしてシリアルへ送る（受信側: tools/screenshot.py）---
static void sendScreenshot() {
  size_t len = 0;
  void* png = board::createPng(canvas, &len);
  if (png == nullptr) {
    Serial.println("SCREENSHOT:ERROR");
    return;
  }
  Serial.flush();
  Serial.printf("\nSCREENSHOT:BEGIN %u\n", (unsigned)len);
  Serial.write((const uint8_t*)png, len);
  Serial.println("\nSCREENSHOT:END");
  Serial.flush();
  free(png);
}

//--- シリアルから時刻設定・スクリーンショット要求 ---
void handleSerialTimeSet() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (serialBuffer.length() > 0) {
        // "2025/06/14 08:30:00" 形式で解析
        int year, month, day, hour, minute, second;
        serialBuffer.trim();
        if (serialBuffer == "screenshot") {
          sendScreenshot();
        } else if (serialBuffer.startsWith("say ")) {
          speechSay(serialBuffer.c_str() + 4);
        } else if (sscanf(serialBuffer.c_str(), "%d/%d/%d %d:%d:%d",
                   &year, &month, &day, &hour, &minute, &second) == 6) {

          if (rtc_ok) {
            struct tm t = {};
            t.tm_year = year - 1900;  // tm_yearは1900年からの年数
            t.tm_mon = month - 1;     // tm_monは0-11
            t.tm_mday = day;
            t.tm_hour = hour;
            t.tm_min = minute;
            t.tm_sec = second;

            if (board::clockSet(t)) {
              serialTimeSet = true;
              Serial.println(String(board::HAS_RTC ? "RTC" : "") + "時刻を設定しました: " + formatDateTime(t));
            } else {
              Serial.println("エラー: 時刻の設定に失敗しました");
            }
          } else {
            Serial.println("エラー: RTCが初期化されていません");
          }
        } else {
          Serial.println("エラー: 時刻形式が正しくありません");
          Serial.println("正しい形式: YYYY/MM/DD HH:MM:SS");
          Serial.println("例: 2025/06/14 08:30:00");
        }
        serialBuffer = "";
      }
    } else {
      serialBuffer += c;
    }
  }
}

//--- スケジュール読み込み ---
void loadSchedules() {
  if (!sdcard_ok) {
    Serial.println("SDカードが利用できません");
    return;
  }

  String csvContent;
  if (!board::readCsv(csvContent)) {
    Serial.println("スケジュールファイルが見つかりません: " + String(board::SCHEDULE_FILE));
    return;
  }
  Serial.println("スケジュールファイルを読み込み中...");

  // CSV_Parserのコンストラクタでデータを渡す
  CSV_Parser cp((char*)csvContent.c_str(), "sss", true, ',');

  char **start = (char **)cp[0];
  char **stop = (char **)cp[1];
  char **action = (char **)cp[2];
  size_t rows = cp.getRowsCount();

  Serial.println("読み込まれた行数: " + String(rows));

  schedules.clear();
  for (size_t i = 0; i < rows; ++i) {
    Schedule sch;
    sch.start = parseDateTime(String(start[i]));
    sch.stop  = parseDateTime(String(stop[i]));
    String s = String(action[i]);
    // BOM除去
    if (i == 0 && s.startsWith("\xEF\xBB\xBF")) s.remove(0, 3);
    sch.action = s;
    schedules.push_back(sch);
    Serial.println("スケジュール" + String(i+1) + ": " + sch.action);
  }
}


//--- NTP同期 ---
bool syncNTP() {
  // JST (UTC+9) をPOSIX形式で指定してNTP同期開始
  configTzTime("JST-9", "ntp.nict.jp", "pool.ntp.org");

  bool synced = false;
  // NTPが実際に同期完了するまで待機（最大10秒）
  for (int i = 0; i < 20; i++) {
    if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
      synced = true;
      break;
    }
    delay(500);
  }

  // RTC のない機種は、再起動で残ったシステム時計を同期成功と誤認しないようにする
  if (!board::HAS_RTC && !synced) return false;

  struct tm timeinfo;
  if (getLocalTime(&timeinfo)) {
    if (rtc_ok) {
      board::clockSet(timeinfo);
    }
    Serial.println("NTP同期成功: " + formatDateTime(timeinfo));
    return true;
  }
  return false;
}

//--- Wi-Fi初期化とNTP同期 ---
void initWiFi() {
  if (standalone_mode) {
    Serial.println("スタンドアロンモード: Wi-Fiスキップ");
    WiFi.mode(WIFI_OFF);
    bootStep(STEP_WIFI, BOOT_SKIP, "スタンドアロンモード");
    bootStep(STEP_NTP, BOOT_SKIP, board::CLOCK_FALLBACK);
    return;
  }

  board::wifiPrepare();

  // パニックリセット後はスキップ（フェイルセーフ）
  esp_reset_reason_t reason = esp_reset_reason();
  if (reason == ESP_RST_PANIC || reason == ESP_RST_TASK_WDT || reason == ESP_RST_INT_WDT) {
    Serial.println("Wi-Fi: パニックリセット後 - スキップ");
    WiFi.mode(WIFI_OFF);
    bootStep(STEP_WIFI, BOOT_FAIL, "前回クラッシュのためスキップ");
    bootStep(STEP_NTP, BOOT_SKIP, board::CLOCK_FALLBACK);
    return;
  }

  WiFiManager wm;
  wm.setConfigPortalTimeout(180);

  bootHint = String("未設定時はSSID「") + board::AP_NAME + "」に接続して設定";
  bootStep(STEP_WIFI, BOOT_RUNNING, "接続中…");

  if (wm.autoConnect(board::AP_NAME)) {
    wifi_ok = true;
    Serial.println("Wi-Fi接続成功: " + WiFi.localIP().toString());
    bootHint = "";
    bootStep(STEP_WIFI, BOOT_OK, WiFi.localIP().toString());
    bootStep(STEP_NTP, BOOT_RUNNING, "同期中…");

    if (syncNTP()) {
      bootStep(STEP_NTP, BOOT_OK, board::NTP_OK_DETAIL);
    } else {
      Serial.println(String("NTP同期失敗 - ") + board::CLOCK_FALLBACK);
      bootStep(STEP_NTP, BOOT_WARN, String("失敗 - ") + board::CLOCK_FALLBACK);
    }
  } else {
    Serial.println(String("Wi-Fi接続失敗 - ") + board::CLOCK_FALLBACK);
    WiFi.mode(WIFI_OFF);
    bootHint = "";
    bootStep(STEP_WIFI, BOOT_FAIL, "接続失敗");
    bootStep(STEP_NTP, BOOT_SKIP, board::CLOCK_FALLBACK);
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  // タイムゾーンをJSTに固定（NTP/WiFi未接続時も有効）
  setenv("TZ", "JST-9", 1);
  tzset();

  board::begin(C_BG);
  speechBegin();

  canvas.setColorDepth(16);
  canvas.setPsram(true);
  canvas.createSprite(SCREEN_WIDTH, SCREEN_HEIGHT);

  // 初期化画面
  showBootScreen();

  // RTC初期化
  bootStep(STEP_RTC, BOOT_RUNNING, "初期化中…");
  initRTC();

  if (rtc_ok) {
    struct tm t;
    if (isRTCTimeValid() && board::clockGet(&t)) {
      bootStep(STEP_RTC, BOOT_OK, formatDateTime(t));
    } else {
      bootStep(STEP_RTC, BOOT_WARN, "時刻未設定");
    }
  } else {
    bootStep(STEP_RTC, BOOT_FAIL, board::CLOCK_FAIL_DETAIL);
  }

  // 起動モード選択（5秒でスタンドアロン自動移行）
  showModeSelectionScreen();
  showBootScreen();

  // Wi-Fi + NTP（スタンドアロンモード時はスキップ）
  initWiFi();

  // スタンドアロンモードかつ時刻が未設定の場合は時刻設定を促す
  // （RTC のない機種は Wi-Fi・NTP に失敗したときも同様）
  if ((standalone_mode || !board::HAS_RTC) && !isRTCTimeValid()) {
    showTimeSetScreen();
    showBootScreen();
  }

  // SDカード初期化
  bootStep(STEP_SD, BOOT_RUNNING, "初期化中…");
  sdcard_ok = board::storageBegin();

  if (sdcard_ok) {
    bootStep(STEP_SD, board::storageCached() ? BOOT_WARN : BOOT_OK, board::storageDetail());
    bootStep(STEP_SCHEDULE, BOOT_RUNNING, "読み込み中…");
    loadSchedules();

    if (schedules.size() > 0) {
      bootStep(STEP_SCHEDULE, BOOT_OK, String(schedules.size()) + "件");
    } else {
      bootStep(STEP_SCHEDULE, BOOT_WARN, "見つかりません");
    }
  } else {
    bootStep(STEP_SD, BOOT_FAIL, board::storageDetail());
    bootStep(STEP_SCHEDULE, BOOT_SKIP, "");
  }

  speechSetup();

  // 使用方法の表示
  Serial.println("\n=== 時刻設定方法 ===");
  Serial.println("シリアルで以下の形式で時刻を送信してください:");
  Serial.println("YYYY/MM/DD HH:MM:SS");
  Serial.println("例: 2025/06/14 08:30:00");
  Serial.println("画面のスクリーンショット: screenshot（tools/screenshot.py で受信）");
  Serial.println("読み上げの確認: say 選手受付の、じかんです。");

  delay(2000); // 初期化結果を表示
}

//==================== メイン画面 ====================
static void renderBottom(time_t now, bool valid) {
  clearCardArea(R_BOTTOM);
  future_max_offset = 0;

  if (renderBottomMessage(valid)) return;

  std::vector<const Schedule*> ongoing, future;
  for (auto& s : schedules) {
    if (now >= s.start && now < s.stop) ongoing.push_back(&s);
    else if (s.start > now)             future.push_back(&s);
  }
  auto byStart = [](const Schedule* a, const Schedule* b) { return a->start < b->start; };
  std::stable_sort(ongoing.begin(), ongoing.end(), byStart);
  std::stable_sort(future.begin(), future.end(), byStart);

  renderOngoing(ongoing, now);
  renderFuture(future, now);
}

//--- メイン画面の状態 ---
bool     needFullRedraw   = true;
bool     needBottomRedraw = false;
bool     prevTimeValid    = false;
time_t   prevShownTime    = 0;
uint32_t lastTimePoll     = 0;
const uint32_t TIME_POLL_MS = 100;

static void handleMainTouch() {
  board::update();
  auto td = board::touch();
  if (!td.wasPressed()) return;

  if (BTN_TIME_SET.contains(td.x, td.y, HEADER_TOUCH_PAD)) {
    showTimeSetScreen();
    needFullRedraw = true;
  } else if (BTN_VOICE.contains(td.x, td.y, HEADER_TOUCH_PAD)) {
    speechToggle();
    renderVoiceButton();
    pushArea(BTN_VOICE.x, BTN_VOICE.y, BTN_VOICE.w, BTN_VOICE.h);
  } else if (BTN_UP.contains(td.x, td.y, ARROW_TOUCH_PAD)) {
    if (future_scroll_offset > 0) {
      future_scroll_offset--;
      needBottomRedraw = true;
    }
  } else if (BTN_DOWN.contains(td.x, td.y, ARROW_TOUCH_PAD)) {
    if (future_scroll_offset < future_max_offset) {
      future_scroll_offset++;
      needBottomRedraw = true;
    }
  }
}

void loop() {
  // シリアルからの時刻設定をチェック
  handleSerialTimeSet();
  handleMainTouch();

  if (!needFullRedraw && !needBottomRedraw && millis() - lastTimePoll < TIME_POLL_MS) {
    delay(10);
    return;
  }
  lastTimePoll = millis();

  // 現在時刻取得
  struct tm t = {};
  bool time_valid = rtc_ok && board::clockGet(&t);
  time_t current_time = 0;
  if (time_valid) {
    current_time = mktime(&t);  // 曜日(tm_wday)もここで確定する
  }

  if (needFullRedraw) {
    canvas.fillScreen(C_BG);
    renderHeader();
    renderClock(t, time_valid);
    renderBottom(current_time, time_valid);
    pushArea(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
  } else {
    // 予定の開始・終了は分単位なので、分が変わったときに予定欄もまとめて更新する
    bool minuteChanged = (time_valid != prevTimeValid) || (current_time / 60 != prevShownTime / 60);
    if (minuteChanged) {
      renderClock(t, time_valid);
      renderBottom(current_time, time_valid);
      pushCardArea(R_CLOCK);
      pushCardArea(R_BOTTOM);
    } else {
      if (current_time != prevShownTime) {
        // 毎秒の更新は秒表示の小領域だけを転送
        drawSeconds(t, time_valid);
        Rect s = secondsRect();
        pushArea(s.x, s.y, s.w, s.h);
      }
      if (needBottomRedraw) {
        renderBottom(current_time, time_valid);
        pushCardArea(R_BOTTOM);
      }
    }
  }

  needFullRedraw   = false;
  needBottomRedraw = false;
  prevTimeValid    = time_valid;
  prevShownTime    = current_time;

  // 描画の後に始める（分の変わり目の全体更新と音声合成の開始を重ねない）
  speechTick(time_valid, t, current_time);

  delay(10);
}

/*
=== 使用方法 ===
1. 必要なライブラリをインストール:
   - ArtronShop_RX8130CE by ArtronShop

2. SDカードに schedule.csv を配置
   CSVファイル例:
   start,stop,action
   2025/6/8 9:00,2025/6/8 10:00,会議
   2025/6/8 14:00,2025/6/8 15:00,プレゼン

3. コンパイル・アップロード・実行

4. シリアルモニターを開いて時刻設定:
   例: 2025/06/14 08:30:00

RX8130CEの初期化に失敗する場合は、ハードウェア接続を確認してください。
*/
