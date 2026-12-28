// D1 のブザーで声を聞き取れるようにする加工（24kHz の合成音声 → 16kHz）。
// 小さな受動ブザーは 2.7kHz 付近だけがよく鳴り、低い音はほとんど出ない。低音を捨てて中高音を持ち上げ、
// 音量を均したうえで振れ幅を超えるまで増幅する（超えた分は RP2040 が頭打ちにして平均音量を稼ぐ）。
// 値は実機で聞き比べて決めた。PC の試験（tools/sim）でも同じものを使う。
#pragma once

#include <math.h>
#include <stdint.h>

#include "d1_link.h"

class D1VoiceFx {
  static constexpr float RATE = 24000.0f;
  static constexpr float GAIN = 126.0f;        // 大きいほど音量が上がり、歪みも増える
  static constexpr float COMP_THRESHOLD = 0.0398f;   // -28dB
  static constexpr float COMP_RATIO     = 6.0f;
  static constexpr int   COMP_INTERVAL  = 8;   // 圧縮の強さを計算し直す間隔（サンプル）

  struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set(float nb0, float nb1, float nb2, float a0, float na1, float na2) {
      b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
    }
    float run(float x) {
      const float y = b0 * x + z1;
      z1 = b1 * x - a1 * y + z2;
      z2 = b2 * x - a2 * y;
      return y;
    }
  };

  Biquad high1_, high2_, presence_, low1_, low2_;
  float power_ = 0, compGain_ = 1;
  int   compCount_ = 0, phase_ = 0;
  float h_[4] = {};   // 直近4サンプル（24kHz → 16kHz の補間用）

public:
  D1VoiceFx() { reset(); }

  void reset() {
    high1_ = high2_ = presence_ = low1_ = low2_ = Biquad();
    auto omega = [](float f) { return 2.0f * (float)M_PI * f / RATE; };
    {  // 700Hz 以下を切る（2段）
      const float w = omega(700), c = cosf(w), al = sinf(w) / (2 * 0.707f);
      for (Biquad* q : { &high1_, &high2_ }) q->set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    {  // 1.5kHz 付近を 5dB 持ち上げる
      const float w = omega(1500), c = cosf(w), al = sinf(w) / (2 * 0.8f), a = powf(10, 5.0f / 40);
      presence_.set(1 + al * a, -2 * c, 1 - al * a, 1 + al / a, -2 * c, 1 - al / a);
    }
    {  // 6kHz 以上を切る（2段。16kHz への変換で折り返さないように）
      const float w = omega(6000), c = cosf(w), al = sinf(w) / (2 * 0.707f);
      for (Biquad* q : { &low1_, &low2_ }) q->set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    power_ = 0; compGain_ = 1; compCount_ = 0; phase_ = 0;
    for (float& v : h_) v = 0;
  }

  //--- 1サンプル入れる。3回に2回 out(int16_t) を呼ぶ ---
  template <typename Out>
  void push(int16_t sample, Out out) {
    float x = presence_.run(high2_.run(high1_.run(sample / 32768.0f)));

    // 圧縮（立ち上がり 2ms、戻り 60ms）
    const float p = x * x;
    constexpr float ATTACK = 1 / (0.002f * RATE), RELEASE = 1 / (0.060f * RATE);
    power_ += (p - power_) * (p > power_ ? ATTACK : RELEASE);
    if (compCount_ == 0) {
      const float over = power_ / (COMP_THRESHOLD * COMP_THRESHOLD);
      compGain_ = over > 1 ? powf(over, (1 / COMP_RATIO - 1) / 2) : 1;
    }
    compCount_ = (compCount_ + 1) % COMP_INTERVAL;

    h_[0] = h_[1]; h_[1] = h_[2]; h_[2] = h_[3];
    h_[3] = low2_.run(low1_.run(x * compGain_));

    // 24kHz の 0, 1.5, 3, 4.5 … の位置を取り出す
    if (phase_ == 0)      emit(h_[1], out);
    else if (phase_ == 1) emit((9 * (h_[1] + h_[2]) - (h_[0] + h_[3])) / 16, out);
    phase_ = (phase_ + 1) % 3;
  }

private:
  template <typename Out>
  static void emit(float v, Out& out) {
    v *= GAIN * d1link::VOICE_FULL;
    out((int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v));
  }
};
