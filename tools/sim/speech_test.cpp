// 読み上げの試験。src/main.cpp の読み上げ処理を、実機と同じ音声合成ライブラリで PC 上で動かす。
//
//   ./tools/sim/build.sh speech       # Tab5
//   ./tools/sim/build.sh speech d1    # D1（ブザー用の加工と圧縮を通した波形になる）
//
// ・microsd/schedule.csv のすべての予定名を、microsd/readings.csv の読みで合成できること
// ・時報・開始・予告が正しい時刻に、正しい順で読み上げられること
// 合成した音声は tools/sim/build/speech_{tab5,d1}/*.wav に出力する（耳で確かめる用）。

#include "../../src/main.cpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace {

std::string wavDir;
int failures = 0;
int wavCount = 0;
std::vector<double> levels;

void check(bool ok, const std::string& what) {
  printf("%s %s\n", ok ? "OK " : "NG ", what.c_str());
  if (!ok) failures++;
}

void saveWav() {
  char name[32];
  snprintf(name, sizeof(name), "/%03d.wav", ++wavCount);
  FILE* fp = fopen((wavDir + name).c_str(), "wb");
  if (!fp) { check(false, "WAV を書き込めません: " + wavDir + name); return; }
  const uint32_t rate = sim::PCM_RATE, bytes = sim::pcm.size() * 2, riff = bytes + 36, fmtLen = 16, byteRate = rate * 2;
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
#if defined(BOARD_SENSECAP_D1)
      // ブザーで聞こえる音量を保ちつつ、歪ませすぎない範囲（実機で選んだ音は約0.6）
      double sum = 0;
      for (int16_t v : sim::pcm) sum += (double)v * v;
      const double level = std::sqrt(sum / sim::pcm.size()) / 32767;
      levels.push_back(level);
      if (level < 0.45 || level > 0.72) check(false, "平均音量が範囲外: " + std::to_string(level));
#endif
      printf("    %03d.wav %4.1f秒 %s\n", wavCount, (double)sim::pcm.size() / sim::PCM_RATE, speechVoice.accent());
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
  speechSetup();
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

  if (!levels.empty()) {
    double sum = 0;
    for (double v : levels) sum += v;
    printf("平均音量: 平均 %.2f, 最小 %.2f, 最大 %.2f\n", sum / levels.size(),
           *std::min_element(levels.begin(), levels.end()), *std::max_element(levels.begin(), levels.end()));
  }
  printf("%s（失敗 %d 件）\n", failures ? "NG" : "すべて成功", failures);
  return failures ? 1 : 0;
}
