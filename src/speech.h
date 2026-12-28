// 時報と予定の読み上げ（Koyori-TTS Nano）。
// main.cpp から一度だけ include される（Schedule と schedules は main.cpp のものを使う）。
//
// Koyori は漢字を読めないため、予定名は SD カードの readings.csv（word,reading）でかなに置き換える。
// 読めない予定名は「よていの、じかんです」のように予定名を省いて読み上げる。
#pragma once

#include <KoyoriNano.h>
#include <Preferences.h>
#include <deque>
#include <string>

//==================== 設定 ====================
const int NOTICE_BEFORE_MIN = 5;    // 予定の何分前に予告するか（変えるときは NOTICE_TEXT も合わせる）
const int CHIME_FROM_HOUR   = 6;    // 時報を鳴らす時間帯（この時から）
const int CHIME_TO_HOUR     = 22;   // （この時まで）
const int SPEECH_GRACE_SEC  = 10;   // 分が変わってからこの秒数を過ぎていたら読み上げない

const char* const START_TEXT  = "の、じかんです。";
const char* const NOTICE_TEXT = "の、ごふんまえです。";
const char* const NO_READING  = "よてい";

// {読み:n} はアクセント核の指定（15時は推定だと「じゅう・ごじ」に割れるため）
const char* const HOUR_TEXT[24] = {
  "れいじです。", "いちじです。", "にじです。", "さんじです。", "よじです。", "ごじです。",
  "ろくじです。", "しちじです。", "はちじです。", "くじです。", "じゅうじです。", "じゅういちじです。",
  "じゅうにじです。", "じゅうさんじです。", "じゅうよじです。", "{じゅうごじです:4}。", "じゅうろくじです。", "じゅうしちじです。",
  "じゅうはちじです。", "じゅうくじです。", "にじゅうじです。", "にじゅういちじです。", "にじゅうにじです。", "にじゅうさんじです。",
};

//==================== 状態 ====================
struct Utterance {
  std::string text;
  std::string fallback;   // text を合成できなかったときに代わりに読む文（空なら何もしない）
};

static KoyoriNano   speechVoice;
static bool speechReady = false;
static bool speechOn    = true;
static std::deque<Utterance> speechQueue;
static Utterance speechCurrent;
static bool   speechActive     = false;
static time_t speechLastMinute = 0;
static std::vector<std::pair<std::string, std::string>> speechReadings;   // 語 → かな

//==================== 読みへの置き換え ====================
//--- readings.csv（1行目は見出し）を読み込む ---
static void speechLoadReadings() {
  speechReadings.clear();
  String content;
  if (!board::readFile(board::READINGS_FILE, content)) {
    Serial.println("読み仮名ファイルが見つかりません: " + String(board::READINGS_FILE));
    return;
  }
  const std::string csv = content.c_str();
  bool header = true;
  for (size_t pos = 0; pos < csv.size();) {
    size_t eol = csv.find('\n', pos);
    if (eol == std::string::npos) eol = csv.size();
    std::string line = csv.substr(pos, eol - pos);
    pos = eol + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (header) { header = false; continue; }
    size_t comma = line.find(',');
    if (comma == std::string::npos || comma == 0 || comma + 1 == line.size()) continue;
    speechReadings.push_back({ line.substr(0, comma), line.substr(comma + 1) });
  }
  Serial.println("読み仮名: " + String((unsigned)speechReadings.size()) + "語");
}

//--- 登録された語を、長いものを優先してかなに置き換える ---
static std::string speechToKana(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size();) {
    const std::pair<std::string, std::string>* best = nullptr;
    for (auto& r : speechReadings) {
      if (s.compare(i, r.first.size(), r.first) == 0 && (!best || r.first.size() > best->first.size())) best = &r;
    }
    if (best) {
      out += best->second;
      i += best->first.size();
    } else {
      out += s[i++];
    }
  }
  return out;
}

//==================== 再生 ====================
//--- 前の文が終わっていれば次の文を始める ---
static void speechPump() {
  if (!speechReady || speechVoice.isSpeaking()) return;
  const bool chained = speechActive;   // 直前の文に続けて話すときはチャイムを鳴らさない
  if (speechActive) {
    speechActive = false;
    const std::string error = speechVoice.wait() ? "" : speechVoice.error();
    if (!error.empty() && error != "stopped") {
      Serial.println(String("読み上げ失敗: ") + speechCurrent.text.c_str() + " (" + error.c_str() + ")");
      if (!speechCurrent.fallback.empty()) speechQueue.push_front({ speechCurrent.fallback, "" });
    }
  }
  if (speechQueue.empty()) return;
  speechCurrent = speechQueue.front();
  speechQueue.pop_front();
  Serial.println(String("読み上げ: ") + speechCurrent.text.c_str());
  if (!chained) board::speakerChime();
  speechVoice.sayAsync(speechCurrent.text.c_str());
  speechActive = true;   // 開始できなかったときも次の呼び出しで失敗として扱う
}

static void speechSay(const char* text) {
  speechQueue.push_back({ speechToKana(text), "" });
}

static void speechSayAction(const String& action, const char* suffix) {
  speechQueue.push_back({ speechToKana(action.c_str()) + suffix, std::string(NO_READING) + suffix });
}

//--- 分が変わったら、時報・開始した予定・予告の順に読み上げる ---
static void speechTick(bool valid, const struct tm& t, time_t now) {
  speechPump();
  if (!valid || now / 60 == speechLastMinute) return;
  const time_t minute = now / 60;
  speechLastMinute = minute;
  // 時刻設定画面を開いていた間などに過ぎた分は、遅れて読み上げない
  if (!speechReady || !speechOn || t.tm_sec >= SPEECH_GRACE_SEC) return;

  if (t.tm_min == 0 && t.tm_hour >= CHIME_FROM_HOUR && t.tm_hour <= CHIME_TO_HOUR) {
    speechSay(HOUR_TEXT[t.tm_hour]);
  }
  for (auto& s : schedules) {
    if (s.start / 60 == minute) speechSayAction(s.action, START_TEXT);
  }
  for (auto& s : schedules) {
    if (s.start / 60 - NOTICE_BEFORE_MIN == minute) speechSayAction(s.action, NOTICE_TEXT);
  }
}

//==================== 初期化・切り替え ====================
//--- 起動の最初に呼ぶ（RTC の初期化より前）---
static void speechBegin() {
  speechReady = board::speakerBegin() && speechVoice.begin(board::speaker);
  if (!speechReady) {
    Serial.println("スピーカーを初期化できません");
    return;
  }
  Preferences prefs;
  if (prefs.begin("speech", false)) {
    speechOn = prefs.getBool("on", true);
    prefs.end();
  }
}

//--- SD の準備ができた後に呼ぶ ---
static void speechSetup() {
  if (!speechReady) return;
  speechReady = board::speakerCheck();
  if (speechReady) speechLoadReadings();
}

static void speechToggle() {
  if (!speechReady) return;
  speechOn = !speechOn;
  Preferences prefs;
  if (prefs.begin("speech", false)) {
    prefs.putBool("on", speechOn);
    prefs.end();
  }
  if (speechOn) {
    speechSay("よみあげを、オンにしました。");
  } else {
    speechQueue.clear();
    speechVoice.stop();
  }
}
