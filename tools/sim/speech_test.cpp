// 読み上げの試験。src/main.cpp の読み上げ処理を、実機と同じ音声合成ライブラリで PC 上で動かす。
//
//   ./tools/sim/build.sh speech
//
// ・microsd/schedule.csv のすべての予定名を、microsd/readings.csv の読みで合成できること
// ・時報・開始・予告が正しい時刻に、正しい順で読み上げられること
// 合成した音声は tools/sim/build/speech/*.wav に出力する（耳で確かめる用）。

#include "../../src/main.cpp"

#include <algorithm>
#include <set>

namespace {

std::string wavDir;
int failures = 0;
int wavCount = 0;

void check(bool ok, const std::string& what) {
  printf("%s %s\n", ok ? "OK " : "NG ", what.c_str());
  if (!ok) failures++;
}

void saveWav() {
  char name[32];
  snprintf(name, sizeof(name), "/%03d.wav", ++wavCount);
  FILE* fp = fopen((wavDir + name).c_str(), "wb");
  if (!fp) { check(false, "WAV を書き込めません: " + wavDir + name); return; }
  const uint32_t rate = 24000, bytes = sim::pcm.size() * 2, riff = bytes + 36, fmtLen = 16, byteRate = rate * 2;
  const uint16_t pcmFormat = 1, channels = 1, align = 2, bits = 16;
  fwrite("RIFF", 1, 4, fp); fwrite(&riff, 4, 1, fp); fwrite("WAVEfmt ", 1, 8, fp); fwrite(&fmtLen, 4, 1, fp);
  fwrite(&pcmFormat, 2, 1, fp); fwrite(&channels, 2, 1, fp); fwrite(&rate, 4, 1, fp); fwrite(&byteRate, 4, 1, fp);
  fwrite(&align, 2, 1, fp); fwrite(&bits, 2, 1, fp); fwrite("data", 1, 4, fp); fwrite(&bytes, 4, 1, fp);
  fwrite(sim::pcm.data(), 2, sim::pcm.size(), fp);
  fclose(fp);
}

//--- 待ち行列をすべて再生し、合成できた文を順に返す ---
std::vector<std::string> drain() {
  std::vector<std::string> spoken;
  while (true) {
    sim::pcm.clear();
    speechPump();
    if (!speechActive) return spoken;
    if (speechVoice.wait() && !sim::pcm.empty()) {
      spoken.push_back(speechCurrent.text);
      saveWav();
      printf("    %03d.wav %4.1f秒 %s\n", wavCount, sim::pcm.size() / 24000.0, speechVoice.accent());
    }
  }
}

std::vector<std::string> at(const char* when, int second = 0) {
  time_t now = parseDateTime(when) + second;
  speechTick(true, toLocal(now), now);
  return drain();
}

void expect(const char* when, const std::vector<std::string>& want, int second = 0) {
  auto got = at(when, second);
  std::string text;
  for (auto& s : got) text += s;
  check(got == want, std::string(when) + " → " + (text.empty() ? "（なし）" : text));
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  wavDir = argv[1];
  sim::sd_root = argv[2];
  setenv("TZ", "JST-9", 1);
  tzset();

  sdcard_ok = true;
  loadSchedules();
  speechBegin();
  speechLoadReadings();
  check(speechReady && !schedules.empty() && !speechReadings.empty(), "初期化");

  // すべての予定名（代わりの文に落ちないこと）
  std::set<std::string> actions;
  for (auto& s : schedules) actions.insert(s.action.c_str());
  for (auto& a : actions) {
    for (const char* suffix : { START_TEXT, NOTICE_TEXT }) {
      speechSayAction(a.c_str(), suffix);
      const std::string want = speechQueue.back().text;
      check(drain() == std::vector<std::string>{ want }, a + suffix);
    }
  }

  // すべての時報
  for (int h = 0; h < 24; h++) {
    char when[32];
    snprintf(when, sizeof(when), "2026/1/1 %d:00", h);
    if (h >= CHIME_FROM_HOUR && h <= CHIME_TO_HOUR) expect(when, { HOUR_TEXT[h] });
    else expect(when, {});
  }

  // 開始・予告・重なり（microsd/schedule.csv の 2026/10/24、10/25）
  expect("2026/10/24 8:45", { "せんしゅうけつけの、ごふんまえです。" });
  expect("2026/10/24 8:46", {});
  expect("2026/10/24 8:50", { "せんしゅうけつけの、じかんです。" });
  expect("2026/10/24 13:00", { "じゅうさんじです。", "れんしゅうそうこうの、ごふんまえです。" });
  expect("2026/10/25 9:00", { "くじです。", "せんしゅうけつけの、じかんです。" });
  expect("2026/10/25 13:00", { "じゅうさんじです。", "ねんりょうけいそくの、じかんです。" });

  // 同じ分に2回読み上げない・遅れたら読み上げない
  expect("2026/10/25 13:00", {}, 5);
  expect("2026/10/25 12:30", {}, SPEECH_GRACE_SEC);

  // 読めない予定名・長すぎる予定名は、予定名を省いて読み上げる
  const time_t base = parseDateTime("2026/12/1 10:10");
  std::string longName;
  for (int i = 0; i < 60; i++) longName += "あ";
  schedules = { { base, base + 60, "懇親会" }, { base + 60, base + 120, longName.c_str() } };
  expect("2026/12/1 10:10", { "よていの、じかんです。" });
  expect("2026/12/1 10:11", { "よていの、じかんです。" });

  // オフの間は読み上げず、オンにすると確認の一声を出す
  speechToggle();
  expect("2026/12/1 11:00", {});
  speechToggle();
  check(drain() == std::vector<std::string>{ "よみあげを、オンにしました。" }, "読み上げをオンに戻す");

  printf("%s（失敗 %d 件）\n", failures ? "NG" : "すべて成功", failures);
  return failures ? 1 : 0;
}
