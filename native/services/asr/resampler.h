#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace diis::asr {

// Service-entry format conversion (ADR-019 decision 3): (L+R)/2 downmix plus a
// band-limited integer-ratio FIR decimation to 16 kHz mono PCM16.
class MonoResampler {
 public:
  static constexpr int kOutputRate = 16000;

  bool configure(int input_rate, int channels, std::string* error = nullptr);
  void reset();

  // `data` is interleaved S16LE for `input_rate`/`channels`; returns 16 kHz mono.
  std::vector<std::int16_t> process(const std::uint8_t* data, std::size_t bytes);

  int input_rate() const { return input_rate_; }
  int channels() const { return channels_; }
  int ratio() const { return ratio_; }

 private:
  void append_downmixed(const std::uint8_t* data, std::size_t frames);
  std::int16_t filter_at(std::uint64_t output_index) const;

  int input_rate_ = 0;
  int channels_ = 0;
  int ratio_ = 0;
  std::vector<float> taps_;
  std::vector<float> history_;
  std::uint64_t history_base_ = 0;
  std::uint64_t input_total_ = 0;
  std::uint64_t next_output_ = 0;
};

}  // namespace diis::asr
