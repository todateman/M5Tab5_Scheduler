// SenseCAP Indicator D1（480x480）用の画面レイアウトと描画。
// タッチや画面遷移の処理は main.cpp にあり、ここは「どこに何を描くか」だけを持つ。
// main.cpp から一度だけ include される（描画ヘルパー・グローバル変数は main.cpp のものを使う）。
#pragma once

const lgfx::IFont* const F_JP16 = &fonts::lgfxJapanGothicP_16;
const lgfx::IFont* const F_JP20 = &fonts::lgfxJapanGothicP_20;
const lgfx::IFont* const F_NUM_S = &fonts::DejaVu40;

//==================== レイアウト ====================
//--- メイン画面 ---
const Rect R_HEADER     = {0, 0, SCREEN_WIDTH, 48};
const Rect R_CLOCK      = {12, 52, 456, 136};
const Rect R_BOTTOM     = {12, 198, 456, 272};
const Rect R_ONGOING    = {12, 198, 456, 152};
const Rect R_FUTURE     = {12, 360, 456, 110};
const Rect BTN_TIME_SET = {356, 4, 112, 40};
const Rect BTN_VOICE    = {334, 60, 124, 32};  // 時計カードの右上（日付の右）
const Rect BTN_UP       = {414, 367, 46, 46};
const Rect BTN_DOWN     = {414, 418, 46, 46};
const int  HEADER_TOUCH_PAD = 8;
const int  ARROW_TOUCH_PAD  = 2;

const int   CLOCK_X    = R_CLOCK.x + 20;    // HH:MM の左端
const int   CLOCK_BASE = R_CLOCK.y + 122;   // 時計数字のベースライン
const float CLOCK_SIZE = 1.5f;
const float SEC_SIZE   = 0.75f;
const int   ONGOING_VISIBLE = 2;
const int   FUTURE_VISIBLE  = 1;

//--- 起動画面 ---
const Rect R_BOOT = {24, 40, 432, 396};

//--- 起動モード選択画面 ---
const Rect R_MODE_WIFI  = {24, 92, 432, 140};
const Rect R_MODE_SA    = {24, 246, 432, 140};
const Rect R_MODE_COUNT = {24, 402, 432, 60};

//--- 時刻設定画面 ---
const Rect R_TS_PREVIEW = {130, 6, 338, 36};
const Rect BTN_TS_BACK  = {12, 416, 130, 54};
const Rect BTN_TS_OK    = {154, 416, 314, 54};
const int  TS_BTN_PAD   = 4;   // −/＋ ボタンのタッチ余白
static Rect tsCard(int i)  { return { 12 + (i % 2) * 234, 46 + (i / 2) * 122, 222, 114 }; }
static Rect tsMinus(int i) { Rect c = tsCard(i); return { c.x + 10,  c.y + 60, 96, 46 }; }
static Rect tsPlus(int i)  { Rect c = tsCard(i); return { c.x + 116, c.y + 60, 96, 46 }; }

//==================== 起動画面 ====================
static void renderBootCard() {
  clearCardArea(R_BOOT);
  drawCard(R_BOOT);
  int cx = R_BOOT.x + R_BOOT.w / 2;
  drawText(board::BOOT_TITLE, cx, R_BOOT.y + 40, F_JP28, C_TEXT, Datum::middle_center);
  drawText("初期化しています…", cx, R_BOOT.y + 74, F_JP16, C_SUB, Datum::middle_center);

  const int left = R_BOOT.x + 20, right = R_BOOT.x + R_BOOT.w - 20;
  for (int i = 0; i < STEP_COUNT; i++) {
    int y = R_BOOT.y + 122 + i * 50;
    if (i > 0) canvas.drawFastHLine(left, y - 25, right - left, C_BORDER);
    BootState st = bootStates[i];
    drawStatusIcon(left + 14, y, st);
    int tx = left + 40;
    int tw = drawText(BOOT_LABELS[i], tx, y, F_JP20, st == BOOT_PENDING ? C_SUB : C_TEXT, Datum::middle_left);
    uint32_t dc = (st == BOOT_FAIL) ? C_ERR : (st == BOOT_WARN) ? C_WARN : (st == BOOT_RUNNING) ? C_ACCENT : C_SUB;
    drawText(fitText(bootDetails[i], right - tx - tw - 12, F_JP16), right, y, F_JP16, dc, Datum::middle_right);
  }
  if (bootHint.length() > 0) {
    drawText(fitText(bootHint, R_BOOT.w - 24, F_JP16), cx, R_BOOT.y + R_BOOT.h - 28, F_JP16, C_SUB, Datum::middle_center);
  }
}

//==================== 起動モード選択画面 ====================
static void renderModeCard(bool wifi, bool pressed) {
  const Rect& r = wifi ? R_MODE_WIFI : R_MODE_SA;
  uint32_t accent = wifi ? C_ACCENT : C_LIVE;
  uint32_t tint   = wifi ? C_ACCENT_BG : C_LIVE_BG;
  clearCardArea(r);
  if (pressed)    drawCard(r, tint, accent, 4);
  else if (!wifi) drawCard(r, C_CARD, accent, 3);   // タイムアウト時の既定
  else            drawCard(r);
  int ix = r.x + 80, cy = r.y + r.h / 2;
  uint32_t iconBg = pressed ? C_WHITE : tint;
  canvas.fillSmoothCircle(ix, cy, 52, iconBg);
  if (wifi) drawWifiIcon(ix, cy, accent);
  else      drawClockIcon(ix, cy, accent, iconBg);
  int tx = r.x + 156;
  drawText(wifi ? "Wi-Fi接続" : "スタンドアロン", tx, cy - 20, F_JP32, C_TEXT, Datum::middle_left);
  drawText(wifi ? "NTPで時刻を自動同期" : board::STANDALONE_DESC, tx, cy + 24, F_JP20, C_SUB, Datum::middle_left);
}

static void renderModeCountdown(uint32_t remainMs, uint32_t timeoutMs) {
  const Rect& r = R_MODE_COUNT;
  canvas.fillRect(r.x, r.y, r.w, r.h, C_BG);
  int sec = (remainMs + 999) / 1000;
  drawText(String(sec) + " 秒後にスタンドアロンモードで起動します", SCREEN_WIDTH / 2, r.y + 16,
           F_JP20, C_SUB, Datum::middle_center);
  drawProgress(r.x + 30, r.y + 42, r.w - 60, 8, (float)remainMs / timeoutMs, C_LIVE);
}

static void renderModeScreen(uint32_t timeoutMs) {
  canvas.fillScreen(C_BG);
  drawText("起動モードを選択", SCREEN_WIDTH / 2, 32, F_JP28, C_TEXT, Datum::middle_center);
  drawText("タップして選択してください", SCREEN_WIDTH / 2, 66, F_JP20, C_SUB, Datum::middle_center);
  renderModeCard(true, false);
  renderModeCard(false, false);
  renderModeCountdown(timeoutMs, timeoutMs);
}

//==================== 時刻設定画面 ====================
static void renderTimeSetPreview(const struct tm& t) {
  const Rect& r = R_TS_PREVIEW;
  canvas.fillRect(r.x, r.y, r.w, r.h, C_BG);
  struct tm n = t;
  n.tm_isdst = -1;
  mktime(&n);  // 曜日の算出用
  char buf[64];
  snprintf(buf, sizeof(buf), "%04d/%d/%d（%s） %02d:%02d:%02d",
           t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, WDAY_JA[n.tm_wday], t.tm_hour, t.tm_min, t.tm_sec);
  drawText(buf, r.x + r.w, r.y + r.h / 2, F_JP24, C_TEXT, Datum::middle_right);
}

// pressed: -1=なし, 0=−, 1=＋
static void renderTimeSetField(int i, const char* label, int value, int pressed) {
  const Rect c = tsCard(i);
  clearCardArea(c);
  drawCard(c);
  drawText(label, c.x + 16, c.y + 12, F_JP20, C_SUB, Datum::top_left);
  char valBuf[8];
  snprintf(valBuf, sizeof(valBuf), (i == 0) ? "%04d" : "%02d", value);
  drawText(valBuf, c.x + c.w / 2, c.y + 32, F_NUM_S, C_TEXT, Datum::middle_center);
  drawStepButton(tsMinus(i), false, pressed == 0);
  drawStepButton(tsPlus(i),  true,  pressed == 1);
}

static void renderTimeSetBack(bool pressed) {
  if (pressed) drawPillButton(BTN_TS_BACK, "戻る", C_BG, C_TEXT, F_JP24, C_MUTED);
  else         drawPillButton(BTN_TS_BACK, "戻る", C_CARD, C_TEXT, F_JP24, C_BORDER);
}

static void renderTimeSetOk(bool pressed) {
  uint32_t fill = pressed ? C_ACCENT_DK : C_ACCENT;
  drawPillButton(BTN_TS_OK, board::TIME_OK_LABEL, fill, C_WHITE, F_JP24, fill);
}

static void renderTimeSetTitle() {
  drawText("時刻設定", 14, 24, F_JP24, C_TEXT, Datum::middle_left);
}

//==================== メイン画面 ====================
//--- ステータスの点とラベルを右端 xRight に揃えて描き、左端の x を返す ---
static int drawStatusDot(int xRight, const char* label, uint32_t dot) {
  canvas.setFont(F_JP16);
  canvas.setTextSize(1);
  int x = xRight - canvas.textWidth(label);
  drawText(label, x, 24, F_JP16, C_SUB, Datum::middle_left);
  canvas.fillSmoothCircle(x - 9, 24, 5, dot);
  return x - 14;
}

static void renderHeader() {
  canvas.fillRect(R_HEADER.x, R_HEADER.y, R_HEADER.w, R_HEADER.h, C_BG);
  canvas.fillSmoothRoundRect(12, 13, 6, 22, 3, C_ACCENT);
  drawText("スケジュール", 26, 24, F_JP24, C_TEXT, Datum::middle_left);

  drawPillButton(BTN_TIME_SET, "時刻設定", C_ACCENT, C_WHITE, F_JP20, C_ACCENT);

  int x = BTN_TIME_SET.x - 12;
  x = drawStatusDot(x, "Wi-Fi", standalone_mode ? C_MUTED : (wifi_ok ? C_LIVE : C_ERR)) - 12;
  x = drawStatusDot(x, "SD", !sdcard_ok ? C_ERR : (board::storageCached() ? C_WARN : C_LIVE)) - 12;
  drawStatusDot(x, board::CLOCK_NAME, isRTCTimeValid() ? C_LIVE : C_ERR);
}

//--- 秒表示の矩形（HH:MM の右隣、ベースライン揃え）---
static Rect secondsRect() {
  canvas.setFont(F_NUM);
  canvas.setTextSize(CLOCK_SIZE);
  int x = CLOCK_X + canvas.textWidth("00:00") + 6;
  int capH = (int)(52 * SEC_SIZE);
  return { x, CLOCK_BASE - capH - 6, R_CLOCK.x + R_CLOCK.w - 4 - x, capH + 10 };
}

static void drawSeconds(const struct tm& t, bool valid) {
  Rect r = secondsRect();
  canvas.fillRect(r.x, r.y, r.w, r.h, C_CARD);
  char buf[8];
  if (valid) snprintf(buf, sizeof(buf), ":%02d", t.tm_sec);
  else       strcpy(buf, ":--");
  drawText(buf, r.x, CLOCK_BASE, F_NUM, valid ? C_SUB : C_ERR, Datum::baseline_left, SEC_SIZE);
}

static void renderVoiceButton() { drawVoiceButton(BTN_VOICE, F_JP16); }

static void renderClock(const struct tm& t, bool valid) {
  clearCardArea(R_CLOCK);
  drawCard(R_CLOCK);

  if (valid) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d年%d月%d日", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    int w = drawText(buf, CLOCK_X, R_CLOCK.y + 12, F_JP24, C_TEXT, Datum::top_left);
    uint32_t wc = (t.tm_wday == 0) ? C_ERR : (t.tm_wday == 6) ? C_ACCENT : C_SUB;
    drawText(String("（") + WDAY_JA[t.tm_wday] + "）", CLOCK_X + w, R_CLOCK.y + 12, F_JP24, wc, Datum::top_left);
  } else {
    drawText("時刻が未設定です", CLOCK_X, R_CLOCK.y + 12, F_JP24, C_ERR, Datum::top_left);
  }

  char buf[8];
  if (valid) snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
  else       strcpy(buf, "--:--");
  drawText(buf, CLOCK_X, CLOCK_BASE, F_NUM, valid ? C_TEXT : C_ERR, Datum::baseline_left, CLOCK_SIZE);
  drawSeconds(t, valid);
  renderVoiceButton();
}

static void drawMessageCard(uint32_t color, const char* title, const char* line1, const char* line2) {
  drawCard(R_BOTTOM);
  int cx = R_BOTTOM.x + R_BOTTOM.w / 2;
  drawAlertIcon(cx, R_BOTTOM.y + 66, 34, color);
  drawText(title, cx, R_BOTTOM.y + 138, F_JP28, color, Datum::middle_center);
  drawText(line1, cx, R_BOTTOM.y + 186, F_JP20, C_SUB, Datum::middle_center);
  drawText(line2, cx, R_BOTTOM.y + 220, F_JP20, C_SUB, Datum::middle_center);
}

static void renderOngoing(const std::vector<const Schedule*>& list, time_t now) {
  const Rect& r = R_ONGOING;
  drawCard(r);
  const int left = r.x + 16, right = r.x + r.w - 16;
  canvas.fillSmoothCircle(left + 6, r.y + 20, 6, C_LIVE);
  drawText("進行中", left + 20, r.y + 20, F_JP20, C_TEXT, Datum::middle_left);
  if (!list.empty()) {
    drawText(String(list.size()) + "件", right, r.y + 20, F_JP16, C_SUB, Datum::middle_right);
  }

  const int top = r.y + 36, bottom = r.y + r.h - 6;
  if (list.empty()) {
    drawText("現在進行中の予定はありません", r.x + r.w / 2, (top + bottom) / 2, F_JP24, C_SUB, Datum::middle_center);
    return;
  }

  // 件数が少ないほど大きく表示
  int n = std::min<int>(list.size(), ONGOING_VISIBLE);
  int rowH = (bottom - top) / n;
  const bool single = (n == 1);
  const lgfx::IFont* metaFont  = single ? F_JP20 : F_JP16;
  const lgfx::IFont* titleFont = single ? F_JP40 : F_JP24;
  const int metaH  = single ? 20 : 16;
  const int titleH = single ? 40 : 24;
  const int gap    = single ? 8 : 3;
  const int barH   = single ? 6 : 4;
  const int contentH = metaH + gap + titleH + gap + barH;
  const int cx = left + 14, cw = right - cx;

  for (int i = 0; i < n; i++) {
    const Schedule& s = *list[i];
    int y = top + i * rowH + (rowH - contentH) / 2;
    canvas.fillSmoothRoundRect(left, y, 4, contentH, 2, C_LIVE);
    drawText(formatRange(s), cx, y, metaFont, C_SUB, Datum::top_left);
    drawText("残り " + formatDuration(s.stop - now), right, y, metaFont, C_LIVE, Datum::top_right);
    // 長いタイトルは一段小さいフォントにしてから省略
    const lgfx::IFont* tf = titleFont;
    canvas.setFont(tf);
    canvas.setTextSize(1);
    if (single && canvas.textWidth(s.action) > cw) tf = F_JP28;
    int ty = y + metaH + gap + (tf == titleFont ? 0 : 6);
    drawText(fitText(s.action, cw, tf), cx, ty, tf, C_TEXT, Datum::top_left);
    float p = (float)(now - s.start) / (float)std::max<time_t>(1, s.stop - s.start);
    drawProgress(cx, y + contentH - barH, cw, barH, p, C_LIVE);
  }
}

static void renderFuture(const std::vector<const Schedule*>& list, time_t now) {
  const Rect& r = R_FUTURE;
  drawCard(r);
  const int left = r.x + 16, right = BTN_UP.x - 10;
  canvas.fillSmoothCircle(left + 6, r.y + 20, 6, C_ACCENT);
  drawText("次の予定", left + 20, r.y + 20, F_JP20, C_TEXT, Datum::middle_left);

  int total = list.size();
  future_max_offset    = std::max(0, total - FUTURE_VISIBLE);
  future_scroll_offset = constrain(future_scroll_offset, 0, future_max_offset);
  drawArrowButton(BTN_UP,   true,  future_scroll_offset > 0);
  drawArrowButton(BTN_DOWN, false, future_scroll_offset < future_max_offset);

  if (total == 0) {
    drawText("今後の予定はありません", (left + right) / 2, r.y + 70, F_JP24, C_SUB, Datum::middle_center);
    return;
  }

  const Schedule& s = *list[future_scroll_offset];
  const int cw = right - left;
  drawText(String(future_scroll_offset + 1) + " / " + String(total), right, r.y + 20, F_JP16, C_SUB, Datum::middle_right);

  String remain = "あと " + formatDuration(s.start - now);
  canvas.setFont(F_JP16);
  canvas.setTextSize(1);
  int rw = canvas.textWidth(remain);
  drawText(remain, right, r.y + 40, F_JP16, C_SUB, Datum::top_right);
  String when = isSameDay(s.start, now) ? formatRange(s) : formatMonthDay(s.start) + " " + formatRange(s);
  drawText(fitText(when, cw - rw - 8, F_JP20), left, r.y + 38, F_JP20, C_ACCENT, Datum::top_left);

  // 長いタイトルは一段小さいフォントにしてから省略
  canvas.setFont(F_JP32);
  canvas.setTextSize(1);
  const lgfx::IFont* tf = (canvas.textWidth(s.action) > cw) ? F_JP24 : F_JP32;
  drawText(fitText(s.action, cw, tf), left, r.y + 84, tf, C_TEXT, Datum::middle_left);
}

//--- 予定を表示できない状態ならメッセージを描いて true を返す ---
static bool renderBottomMessage(bool valid) {
  if (!valid) {
    drawMessageCard(C_WARN, "時刻を設定してください", "右上の「時刻設定」から設定できます",
                    "Wi-Fiモードで起動すると自動で合います");
    return true;
  }
  if (!sdcard_ok) {
    drawMessageCard(C_ERR, "SDカードを確認してください", "読み込めず、内蔵の保存データもありません",
                    board::storageDetail().c_str());
    return true;
  }
  if (schedules.empty()) {
    drawMessageCard(C_WARN, "スケジュールがありません",
                    "SDカード直下に schedule.csv があるか",
                    "CSV形式（start,stop,action）が正しいか");
    return true;
  }
  return false;
}
