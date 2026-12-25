#include "resampler.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace diis::asr {
namespace {

constexpr std::size_t kTaps = 48;

double sinc(double x) {
  if (std::abs(x) < 1e-12) return 1.0;
  const double pi_x = M_PI * x;
  return std::sin(pi_x) / pi_x;
}

std::vector<float> design_lowpass(int ratio) {
  // Cut at 45% of the 16 kHz Nyquist: passband preserved, alias band rejected.
  const double cutoff = 0.45 / static_cast<double>(ratio);
  std::vector<float> taps(kTaps, 0.0F);
  double sum = 0.0;
  const double centre = static_cast<double>(kTaps - 1) / 2.0;
  for (std::size_t n = 0; n < kTaps; ++n) {
    const double window = 0.54 - 0.46 * std::cos(2.0 * M_PI * static_cast<double>(n) /
                                                 static_cast<double>(kTaps - 1));
    const double h = 2.0 * cutoff * sinc(2.0 * cutoff * (static_cast<double>(n) - centre)) * window;
    taps[n] = static_cast<float>(h);
    sum += h;
  }
  for (auto& tap : taps) tap = static_cast<float>(tap / sum);
  return taps;
}

}  // namespace

bool MonoResampler::configure(int input_rate, int channels, std::string* error) {
  if (input_rate != 16000 && input_rate != 48000) {
    if (error) *error = "unsupported input sample rate: " + std::to_string(input_rate);
    return false;
  }
  if (channels != 1 && channels != 2) {
    if (error) *error = "unsupported channel count: " + std::to_string(channels);
    return false;
  }
  input_rate_ = input_rate;
  channels_ = channels;
  ratio_ = input_rate / kOutputRate;
  taps_ = ratio_ == 1 ? std::vector<float>{} : design_lowpass(ratio_);
  reset();
  return true;
}

void MonoResampler::reset() {
  history_.clear();
  history_base_ = 0;
  input_total_ = 0;
  next_output_ = 0;
}

void MonoResampler::append_downmixed(const std::uint8_t* data, std::size_t frames) {
  history_.reserve(history_.size() + frames);
  const auto read_s16 = [](const std::uint8_t* at) {
    std::int16_t value = 0;
    std::memcpy(&value, at, sizeof(value));
    return value;
  };
  for (std::size_t i = 0; i < frames; ++i) {
    float value = 0.0F;
    if (channels_ == 1) {
      value = static_cast<float>(read_s16(data + i * 2));
    } else {
      const double left = static_cast<double>(read_s16(data + i * 4));
      const double right = static_cast<double>(read_s16(data + i * 4 + 2));
      value = static_cast<float>((left + right) / 2.0);
    }
    history_.push_back(value);
  }
  input_total_ += frames;
}

std::int16_t MonoResampler::filter_at(std::uint64_t output_index) const {
  if (ratio_ == 1) {
    const std::uint64_t index = output_index;
    if (index < history_base_) return 0;
    const auto offset = static_cast<std::size_t>(index - history_base_);
    if (offset >= history_.size()) return 0;
    const float value = std::clamp(history_[offset], -32768.0F, 32767.0F);
    return static_cast<std::int16_t>(std::lround(value));
  }

  const std::uint64_t centre = output_index * static_cast<std::uint64_t>(ratio_);
  double acc = 0.0;
  for (std::size_t k = 0; k < taps_.size(); ++k) {
    if (centre < k) continue;
    const std::uint64_t index = centre - k;
    if (index < history_base_) continue;
    const auto offset = static_cast<std::size_t>(index - history_base_);
    if (offset >= history_.size()) continue;
    acc += static_cast<double>(taps_[k]) * static_cast<double>(history_[offset]);
  }
  const double value = std::clamp(acc, -32768.0, 32767.0);
  return static_cast<std::int16_t>(std::lround(value));
}

std::vector<std::int16_t> MonoResampler::process(const std::uint8_t* data, std::size_t bytes) {
  if (input_rate_ == 0 || channels_ == 0) return {};
  const std::size_t frame_bytes = static_cast<std::size_t>(channels_) * 2;
  if (frame_bytes == 0 || bytes % frame_bytes != 0) return {};
  const std::size_t frames = bytes / frame_bytes;
  append_downmixed(data, frames);

  std::vector<std::int16_t> out;
  out.reserve(frames / static_cast<std::size_t>(ratio_) + 1);
  const std::uint64_t limit = input_total_ / static_cast<std::uint64_t>(ratio_);
  while (next_output_ < limit) {
    out.push_back(filter_at(next_output_));
    ++next_output_;
  }

  // Keep only the samples still needed by the next output sample.
  const std::uint64_t need = next_output_ * static_cast<std::uint64_t>(ratio_);
  const std::uint64_t keep_from = need > taps_.size() ? need - taps_.size() : 0;
  if (keep_from > history_base_) {
    const auto drop = static_cast<std::size_t>(keep_from - history_base_);
    if (drop >= history_.size()) {
      history_.clear();
    } else {
      history_.erase(history_.begin(), history_.begin() + static_cast<std::ptrdiff_t>(drop));
    }
    history_base_ = keep_from;
  }
  return out;
}

}  // namespace diis::asr
