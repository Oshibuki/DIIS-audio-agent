#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace diis::tts {

// Service-exit upsampler (docs/20 §格式协商与重采样, ADR-020 决策 6). The
// engine is fixed at 16 kHz mono s16le; the session output may be negotiated
// to 24 kHz (x3/2) or 48 kHz (x3) via deterministic windowed-sinc polyphase
// interpolation, or 16 kHz bit-exact pass-through. No external dependencies,
// no floating-point input order dependence: all index math is integer, every
// output sample is `round(sum(tap[i] * history[c-K+1+i]))` with a fixed tap
// table per rational phase, so chunking never changes the sample stream
// (zero-state continuity across `process()` calls: the phase cursor and the
// trailing input window carry between calls; chunked input yields byte-exact
// the same output as one monolithic call).
//
// Boundary strategy (documented, docs/20 §数据面与格式转换): mid-stream
// `process()` emits an output only once its whole K-tap input window is
// available, so any chunking of one stream yields byte-identical samples;
// `finish()` flushes the final outputs whose centre exists but whose window
// runs past the end, zero-extending the missing taps (the ramp at the very
// start is likewise zero-extension). Taps are DC-normalised, so steady-state
// amplitude is preserved. A stream of N input samples ends at exactly
// ceil(N*L/M) output samples — duration error < 1 output sample, far below
// the 0.5% internal target.
class OutputResampler {
 public:
  static constexpr int kInputRate = 16000;
  static constexpr int kTaps = 48;  // FIR half-width K = kTaps/2 (input samples)

  // `output_rate` must be 16000 (pass-through), 24000 or 48000; anything else
  // returns false without touching existing state.
  bool configure(int output_rate, std::string* error = nullptr);
  void reset();

  // Consumes `samples` 16 kHz mono s16le input samples and returns every
  // output sample whose whole K-tap window is now available. Deterministic.
  std::vector<std::int16_t> process(const std::int16_t* pcm, std::size_t samples);
  // End of stream: emits the remaining outputs (centres inside the consumed
  // input, trailing taps zero-extended). Idempotent until the next process().
  std::vector<std::int16_t> finish();

  bool passthrough() const { return passthrough_; }
  int output_rate() const { return output_rate_; }

 private:
  void build_taps();
  std::vector<std::int16_t> emit(bool final_flush);

  int output_rate_ = 0;
  bool passthrough_ = false;
  int up_ = 1;    // L: output = input * L/M (24k -> 3/2, 48k -> 3/1)
  int down_ = 1;  // M
  std::vector<double> taps_;  // up_ phases x kTaps
  std::vector<float> history_;
  std::uint64_t history_base_ = 0;  // global input index of history_[0]
  std::uint64_t input_total_ = 0;   // consumed input samples since reset
  std::uint64_t next_output_ = 0;   // next output index to emit
};

}  // namespace diis::tts
