// Tab5（1280x720）用の画面レイアウトと描画。
// タッチや画面遷移の処理は main.cpp にあり、ここは「どこに何を描くか」だけを持つ。
// main.cpp から一度だけ include される（描画ヘルパー・グローバル変数は main.cpp のものを使う）。
#pragma once

//==================== レイアウト ====================
//--- メイン画面レイアウト ---
const Rect R_HEADER     = {0, 0, SCREEN_WIDTH, 56};
const Rect R_CLOCK      = {24, 64, 1232, 272};
const Rect R_BOTTOM     = {24, 352, 1232, 344};
const Rect R_ONGOING    = {24, 352, 792, 344};
const Rect R_FUTURE     = {832, 352, 424, 344};
const Rect BTN_TIME_SET = {1088, 8, 168, 40};
const Rect BTN_VOICE    = {888, 8, 176, 40};   // 時刻設定とはタッチ余白が重ならない間隔を空ける
const Rect BTN_UP       = {1114, 366, 52, 52};
const Rect BTN_DOWN     = {1180, 366, 52, 52};

const int   CLOCK_X    = R_CLOCK.x + 48;    // HH:MM の左端
const int   CLOCK_BASE = R_CLOCK.y + 214;   // 時計数字のベースライン
const float CLOCK_SIZE = 3.0f;
const float SEC_SIZE   = 1.5f;
const int   ONGOING_VISIBLE = 3;
const int   FUTURE_VISIBLE  = 2;

//--- 起動画面 ---
const Rect R_BOOT = {240, 80, 800, 560};

//--- 起動モード選択画面 ---
const Rect R_MODE_WIFI  = {160, 170, 460, 300};
const Rect R_MODE_SA    = {660, 170, 460, 300};
const Rect R_MODE_COUNT = {240, 510, 800, 80};

//--- 時刻設定画面 ---
const Rect R_TS_PREVIEW = {560, 24, 680, 72};
const Rect BTN_TS_BACK  = {288, 628, 240, 72};
const Rect BTN_TS_OK    = {552, 628, 440, 72};
const int  TS_BTN_PAD   = 8;   // −/＋ ボタンのタッチ余白
static Rect tsCard(int i)  { return { 64 + (i % 3) * 392, 140 + (i / 3) * 236, 368, 212 }; }
static Rect tsMinus(int i) { Rect c = tsCard(i); return { c.x + 20,  c.y + 136, 156, 60 }; }
static Rect tsPlus(int i)  { Rect c = tsCard(i); return { c.x + 192, c.y + 136, 156, 60 }; }

const int HEADER_TOUCH_PAD = 12;
const int ARROW_TOUCH_PAD  = 6;

//==================== 起動画面 ====================
static void renderBootCard() {
  clearCardArea(R_BOOT);
  drawCard(R_BOOT);
  int cx = R_BOOT.x + R_BOOT.w / 2;
  drawText(board::BOOT_TITLE, cx, R_BOOT.y + 64, F_JP40, C_TEXT, Datum::middle_center);
  drawText("初期化しています…", cx, R_BOOT.y + 110, F_JP24, C_SUB, Datum::middle_center);

  const int left = R_BOOT.x + 64, right = R_BOOT.x + R_BOOT.w - 64;
  for (int i = 0; i < STEP_COUNT; i++) {
    int y = R_BOOT.y + 180 + i * 64;
    if (i > 0) canvas.drawFastHLine(left, y - 32, right - left, C_BORDER);
    BootState st = bootStates[i];
    drawStatusIcon(left + 16, y, st);
    drawText(BOOT_LABELS[i], left + 48, y, F_JP32, st == BOOT_PENDING ? C_SUB : C_TEXT, Datum::middle_left);
    uint32_t dc = (st == BOOT_FAIL) ? C_ERR : (st == BOOT_WARN) ? C_WARN : (st == BOOT_RUNNING) ? C_ACCENT : C_SUB;
    drawText(fitText(bootDetails[i], 380, F_JP24), right, y, F_JP24, dc, Datum::middle_right);
  }
  if (bootHint.length() > 0) {
    drawText(fitText(bootHint, R_BOOT.w - 64, F_JP24), cx, R_BOOT.y + R_BOOT.h - 48, F_JP24, C_SUB, Datum::middle_center);
  }
}

//==================== 起動モード選択画面 ====================
static void renderModeCard(bool wifi, bool pressed) {
  const Rect& r = wifi ? R_MODE_WIFI : R_MODE_SA;
  uint32_t accent = wifi ? C_ACCENT : C_LIVE;
  uint32_t tint   = wifi ? C_ACCENT_BG : C_LIVE_BG;
  clearCardArea(r);
  if (pressed)   drawCard(r, tint, accent, 4);
  else if (!wifi) drawCard(r, C_CARD, accent, 3);   // タイムアウト時の既定
  else           drawCard(r);
  int cx = r.x + r.w / 2, iy = r.y + 92;
  uint32_t iconBg = pressed ? C_WHITE : tint;
  canvas.fillSmoothCircle(cx, iy, 52, iconBg);
  if (wifi) drawWifiIcon(cx, iy, accent);
  else      drawClockIcon(cx, iy, accent, iconBg);
  drawText(wifi ? "Wi-Fi接続" : "スタンドアロン", cx, r.y + 186, F_JP40, C_TEXT, Datum::middle_center);
  drawText(wifi ? "NTPで時刻を自動同期" : board::STANDALONE_DESC, cx, r.y + 238, F_JP28, C_SUB, Datum::middle_center);
}

static void renderModeCountdown(uint32_t remainMs, uint32_t timeoutMs) {
  canvas.fillRect(R_MODE_COUNT.x, R_MODE_COUNT.y, R_MODE_COUNT.w, R_MODE_COUNT.h, C_BG);
  int sec = (remainMs + 999) / 1000;
  drawText(String(sec) + " 秒後にスタンドアロンモードで起動します", SCREEN_WIDTH / 2, R_MODE_COUNT.y + 20,
           F_JP28, C_SUB, Datum::middle_center);
  drawProgress(R_MODE_COUNT.x + 100, R_MODE_COUNT.y + 56, R_MODE_COUNT.w - 200, 8, (float)remainMs / timeoutMs, C_LIVE);
}

static void renderModeScreen(uint32_t timeoutMs) {
  canvas.fillScreen(C_BG);
  drawText("起動モードを選択", SCREEN_WIDTH / 2, 80, F_JP40, C_TEXT, Datum::middle_center);
  drawText("タップして選択してください", SCREEN_WIDTH / 2, 128, F_JP28, C_SUB, Datum::middle_center);
  renderModeCard(true, false);
  renderModeCard(false, false);
  renderModeCountdown(timeoutMs, timeoutMs);
}

//==================== 時刻設定画面 ====================
static void renderTimeSetPreview(const struct tm& t) {
  struct tm n = t;
  n.tm_isdst = -1;
  mktime(&n);  // 曜日の算出用
  char buf[64];
  snprintf(buf, sizeof(buf), "%04d年%d月%d日（%s） %02d:%02d:%02d",
           t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, WDAY_JA[n.tm_wday], t.tm_hour, t.tm_min, t.tm_sec);
  drawText(buf, R_TS_PREVIEW.x + R_TS_PREVIEW.w, R_TS_PREVIEW.y + R_TS_PREVIEW.h / 2, F_JP40, C_TEXT, Datum::middle_right);
}

// pressed: -1=なし, 0=−, 1=＋
static void renderTimeSetField(int i, const char* label, int value, int pressed) {
  const Rect c = tsCard(i);
  clearCardArea(c);
  drawCard(c);
  drawText(label, c.x + 24, c.y + 20, F_JP28, C_SUB, Datum::top_left);
  char valBuf[8];
  snprintf(valBuf, sizeof(valBuf), (i == 0) ? "%04d" : "%02d", value);
  drawText(valBuf, c.x + c.w / 2, c.y + 80, F_NUM, C_TEXT, Datum::middle_center);
  drawStepButton(tsMinus(i), false, pressed == 0);
  drawStepButton(tsPlus(i),  true,  pressed == 1);
}

static void renderTimeSetBack(bool pressed) {
  if (pressed) drawPillButton(BTN_TS_BACK, "戻る", C_BG, C_TEXT, F_JP32, C_MUTED);
  else         drawPillButton(BTN_TS_BACK, "戻る", C_CARD, C_TEXT, F_JP32, C_BORDER);
}

static void renderTimeSetOk(bool pressed) {
  uint32_t fill = pressed ? C_ACCENT_DK : C_ACCENT;
  drawPillButton(BTN_TS_OK, board::TIME_OK_LABEL, fill, C_WHITE, F_JP32, fill);
}

static void renderTimeSetTitle() {
  drawText("時刻設定", 64, 60, F_JP40, C_TEXT, Datum::middle_left);
}

//==================== メイン画面 ====================
//--- 右端 xRight に揃えてステータスチップを描き、左端の x を返す ---
static int drawChip(int xRight, const String& label, bool withDot, uint32_t dot) {
  const int y = 10, h = 36;
  canvas.setFont(F_JP24);
  canvas.setTextSize(1);
  int w = canvas.textWidth(label) + 32 + (withDot ? 20 : 0);
  int x = xRight - w;
  canvas.fillSmoothRoundRect(x, y, w, h, h / 2, C_BORDER);
  canvas.fillSmoothRoundRect(x + 1, y + 1, w - 2, h - 2, h / 2 - 1, C_CARD);
  int tx = x + 16;
  if (withDot) {
    canvas.fillSmoothCircle(tx + 6, y + h / 2, 6, dot);
    tx += 20;
  }
  drawText(label, tx, y + h / 2, F_JP24, C_TEXT, Datum::middle_left);
  return x;
}

static void renderHeader() {
  canvas.fillRect(R_HEADER.x, R_HEADER.y, R_HEADER.w, R_HEADER.h, C_BG);
  canvas.fillSmoothRoundRect(24, 14, 8, 28, 4, C_ACCENT);
  drawText("スケジュール", 44, 28, F_JP32, C_TEXT, Datum::middle_left);

  drawPillButton(BTN_TIME_SET, "時刻設定", C_ACCENT, C_WHITE, F_JP24, C_ACCENT);

  if (!speechReady)  drawPillButton(BTN_VOICE, "読み上げ NG", C_CARD, C_ERR, F_JP24, C_ERR);
  else if (speechOn) drawPillButton(BTN_VOICE, "読み上げ ON", C_ACCENT_BG, C_ACCENT, F_JP24, C_ACCENT);
  else               drawPillButton(BTN_VOICE, "読み上げ OFF", C_CARD, C_SUB, F_JP24, C_BORDER);

  int x = BTN_VOICE.x - 16;
  x = drawChip(x, String(schedules.size()) + "件", false, 0) - 10;
  x = drawChip(x, "Wi-Fi", true, standalone_mode ? C_MUTED : (wifi_ok ? C_LIVE : C_ERR)) - 10;
  x = drawChip(x, "SD", true, sdcard_ok ? C_LIVE : C_ERR) - 10;
  drawChip(x, "RTC", true, rtc_ok ? C_LIVE : C_ERR);
}

//--- 秒表示の矩形（HH:MM の右隣、ベースライン揃え）---
static Rect secondsRect() {
  canvas.setFont(F_NUM);
  canvas.setTextSize(CLOCK_SIZE);
  int x = CLOCK_X + canvas.textWidth("00:00") + 12;
  int capH = (int)(52 * SEC_SIZE);
  return { x, CLOCK_BASE - capH - 10, 200, capH + 20 };
}

static void drawSeconds(const struct tm& t, bool valid) {
  Rect r = secondsRect();
  canvas.fillRect(r.x, r.y, r.w, r.h, C_CARD);
  char buf[8];
  if (valid) snprintf(buf, sizeof(buf), ":%02d", t.tm_sec);
  else       strcpy(buf, ":--");
  drawText(buf, r.x, CLOCK_BASE, F_NUM, valid ? C_SUB : C_ERR, Datum::baseline_left, SEC_SIZE);
}

static void renderClock(const struct tm& t, bool valid) {
  clearCardArea(R_CLOCK);
  drawCard(R_CLOCK);

  char buf[8];
  if (valid) snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
  else       strcpy(buf, "--:--");
  drawText(buf, CLOCK_X, CLOCK_BASE, F_NUM, valid ? C_TEXT : C_ERR, Datum::baseline_left, CLOCK_SIZE);
  drawSeconds(t, valid);

  int rx = R_CLOCK.x + R_CLOCK.w - 48;
  if (valid) {
    drawText(String(t.tm_year + 1900) + "年", rx, R_CLOCK.y + 70, F_JP28, C_SUB, Datum::top_right);
    drawText(String(t.tm_mon + 1) + "月" + String(t.tm_mday) + "日", rx, R_CLOCK.y + 108,
             F_JP40, C_TEXT, Datum::top_right, 1.25f);
    uint32_t wc = (t.tm_wday == 0) ? C_ERR : (t.tm_wday == 6) ? C_ACCENT : C_SUB;
    drawText(String(WDAY_JA[t.tm_wday]) + "曜日", rx, R_CLOCK.y + 172, F_JP32, wc, Datum::top_right);
  } else {
    drawText("時刻が未設定です", rx, R_CLOCK.y + 110, F_JP32, C_ERR, Datum::top_right);
    drawText("「時刻設定」で設定", rx, R_CLOCK.y + 156, F_JP24, C_SUB, Datum::top_right);
  }
}

static void drawMessageCard(uint32_t color, const char* title, const char* line1, const char* line2) {
  drawCard(R_BOTTOM);
  int cx = R_BOTTOM.x + 110, cy = R_BOTTOM.y + R_BOTTOM.h / 2;
  drawAlertIcon(cx, cy, 48, color);
  int tx = R_BOTTOM.x + 200;
  drawText(title, tx, cy - 50, F_JP40, color, Datum::middle_left);
  drawText(line1, tx, cy + 10, F_JP28, C_SUB, Datum::middle_left);
  drawText(line2, tx, cy + 54, F_JP28, C_SUB, Datum::middle_left);
}

static void renderOngoing(const std::vector<const Schedule*>& list, time_t now) {
  const Rect& r = R_ONGOING;
  drawCard(r);
  const int left = r.x + 28, right = r.x + r.w - 28;
  canvas.fillSmoothCircle(left + 8, r.y + 40, 8, C_LIVE);
  drawText("進行中", left + 26, r.y + 40, F_JP32, C_TEXT, Datum::middle_left);
  if (!list.empty()) {
    drawText(String(list.size()) + "件", right, r.y + 40, F_JP28, C_SUB, Datum::middle_right);
  }

  const int top = r.y + 76, bottom = r.y + r.h - 16;
  if (list.empty()) {
    drawText("現在進行中の予定はありません", r.x + r.w / 2, (top + bottom) / 2, F_JP32, C_SUB, Datum::middle_center);
    return;
  }

  // 件数が少ないほど大きく表示
  int n = std::min<int>(list.size(), ONGOING_VISIBLE);
  int rowH = (bottom - top) / n;
  const lgfx::IFont* metaFont = (n >= 3) ? F_JP24 : F_JP28;
  int   metaH     = (n >= 3) ? 24 : 28;
  float titleSize = (n == 1) ? 1.5f : 1.0f;
  int   titleH    = (int)(40 * titleSize);
  int   contentH  = metaH + 6 + titleH + 8 + 6;
  const int cx = left + 24, cw = right - cx;

  for (int i = 0; i < n; i++) {
    const Schedule& s = *list[i];
    int y = top + i * rowH + (rowH - contentH) / 2;
    canvas.fillSmoothRoundRect(left, y, 6, contentH, 3, C_LIVE);
    drawText(formatRange(s), cx, y, metaFont, C_SUB, Datum::top_left);
    drawText("残り " + formatDuration(s.stop - now), right, y, metaFont, C_LIVE, Datum::top_right);
    drawText(fitText(s.action, cw, F_JP40, titleSize), cx, y + metaH + 6, F_JP40, C_TEXT, Datum::top_left, titleSize);
    float p = (float)(now - s.start) / (float)std::max<time_t>(1, s.stop - s.start);
    drawProgress(cx, y + contentH - 6, cw, 6, p, C_LIVE);
  }
}

static void renderFuture(const std::vector<const Schedule*>& list, time_t now) {
  const Rect& r = R_FUTURE;
  drawCard(r);
  const int left = r.x + 24, right = r.x + r.w - 24;
  canvas.fillSmoothCircle(left + 8, r.y + 40, 8, C_ACCENT);
  drawText("次の予定", left + 26, r.y + 40, F_JP32, C_TEXT, Datum::middle_left);

  int total = list.size();
  future_max_offset    = std::max(0, total - FUTURE_VISIBLE);
  future_scroll_offset = constrain(future_scroll_offset, 0, future_max_offset);
  drawArrowButton(BTN_UP,   true,  future_scroll_offset > 0);
  drawArrowButton(BTN_DOWN, false, future_scroll_offset < future_max_offset);

  const int top = r.y + 76, bottom = r.y + r.h - 48;
  if (total == 0) {
    drawText("今後の予定はありません", (left + right) / 2, (top + bottom) / 2, F_JP28, C_SUB, Datum::middle_center);
    return;
  }

  int shown = std::min(FUTURE_VISIBLE, total - future_scroll_offset);
  int rowH  = (bottom - top) / FUTURE_VISIBLE;
  const int cw = right - left;
  for (int i = 0; i < shown; i++) {
    const Schedule& s = *list[future_scroll_offset + i];
    int y = top + i * rowH + (rowH - 100) / 2;
    if (i > 0) canvas.drawFastHLine(left, top + i * rowH, cw, C_BORDER);

    String when = isSameDay(s.start, now) ? formatRange(s) : formatMonthDay(s.start) + " " + formatRange(s);
    drawText(fitText(when, cw, F_JP28), left, y, F_JP28, C_ACCENT, Datum::top_left);

    // 長いタイトルは一段小さいフォントにしてから省略
    canvas.setFont(F_JP40);
    canvas.setTextSize(1);
    const lgfx::IFont* tf = (canvas.textWidth(s.action) > cw) ? F_JP32 : F_JP40;
    drawText(fitText(s.action, cw, tf), left, (tf == F_JP40) ? y + 32 : y + 36, tf, C_TEXT, Datum::top_left);

    drawText("あと " + formatDuration(s.start - now), left, y + 76, F_JP24, C_SUB, Datum::top_left);
  }

  String pos = String(future_scroll_offset + 1);
  if (shown > 1) pos += "-" + String(future_scroll_offset + shown);
  pos += " / " + String(total);
  drawText(pos, right, r.y + r.h - 16, F_JP24, C_SUB, Datum::bottom_right);
}

//--- 予定を表示できない状態ならメッセージを描いて true を返す ---
static bool renderBottomMessage(bool valid) {
  if (!rtc_ok) {
    drawMessageCard(C_ERR, "RTCに接続できません",
                    "右上の「時刻設定」ボタン、またはシリアルで設定できます",
                    "シリアル入力例: 2025/06/14 08:30:00");
    return true;
  }
  if (!valid) {
    drawMessageCard(C_ERR, "RTCから時刻を読み取れません", "RTCの接続を確認してください", "");
    return true;
  }
  if (!sdcard_ok) {
    drawMessageCard(C_ERR, "SDカードを確認してください", "microSDカードが挿入されているか確認してください", "");
    return true;
  }
  if (schedules.empty()) {
    drawMessageCard(C_WARN, "スケジュールが見つかりません",
                    "・SDカード直下に schedule.csv があるか",
                    "・CSV形式（start,stop,action）が正しいか");
    return true;
  }
  return false;
}
