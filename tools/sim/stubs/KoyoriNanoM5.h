// KoyoriNanoM5 の代わり。音声合成は実機と同じライブラリで行い、PCM をスピーカーに送らず溜める。
#pragma once
#include <vector>
#include <KoyoriNano.h>

namespace sim {
  inline std::vector<int16_t> pcm;            // 直前の1文の音声（モノラル）
  constexpr uint32_t PCM_RATE = 24000;
}

class KoyoriNanoM5 : public KoyoriOutput {
public:
  bool begin(bool = true) { return true; }
  bool write(const int16_t* p, size_t n) override {
    sim::pcm.insert(sim::pcm.end(), p, p + n);
    return true;
  }
};
