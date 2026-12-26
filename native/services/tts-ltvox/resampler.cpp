#include "resampler.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace diis::tts {
namespace {

constexpr double kHalfF = static_cast<double>(OutputResampler::kTaps) / 2.0;  // FIR half-width K
constexpr double kCutoff = 0.45;  // input-rate normalised: 7.2 kHz < 8 kHz input Nyquist

double sinc(double x) {
  if (std::abs(x) < 1e-12) return 1.0;
  const double pi_x = M_PI * x;
  return std::sin(pi_x) / pi_x;
}

// Raised-cosine (Hamming) window over |d| <= K, zero at both edges.
float window_at(double d) {
  if (std::abs(d) >= kHalfF) return 0.0F;
  return static_cast<float>(0.54 + 0.46 * std::cos(M_PI * d / kHalfF));
}

}  // namespace

bool OutputResampler::configure(int output_rate, std::string* error) {
  if (output_rate != kInputRate && output_rate != 24000 && output_rate != 48000) {
    if (error) *error = "unsupported output sample rate: " + std::to_string(output_rate);
    return false;
  }
  output_rate_ = output_rate;
  passthrough_ = output_rate == kInputRate;
  up_ = output_rate / 8000;   // 24k -> 3, 48k -> 6, 16k -> 2
  down_ = kInputRate / 8000;  // 2
  if (const int g = std::gcd(up_, down_); g > 1) {
    up_ /= g;
    down_ /= g;
  }
  build_taps();
  reset();
  return true;
}

void OutputResampler::build_taps() {
  // Phase r of the input-stride polyphase: the fractional input position for
  // output j (num = j*down_, r = num % up_) is t = num / up_ = c + r/up_.
  // Tap i covers global input index c - K + 1 + i, offset d = i - K + 1 - a.
  taps_.assign(static_cast<std::size_t>(up_) * kTaps, 0.0);
  if (passthrough_) return;
  for (int r = 0; r < up_; ++r) {
    const double alpha = static_cast<double>(r) / static_cast<double>(up_);
    double* phase = taps_.data() + static_cast<std::size_t>(r) * kTaps;
    double sum = 0.0;
    for (std::size_t i = 0; i < kTaps; ++i) {
      const double d = static_cast<double>(i) - kHalfF + 1.0 - alpha;
      phase[i] = 2.0 * kCutoff * sinc(2.0 * kCutoff * d) * static_cast<double>(window_at(d));
      sum += phase[i];
    }
    for (std::size_t i = 0; i < kTaps; ++i) phase[i] /= sum;  // DC gain 1 per phase
  }
}

void OutputResampler::reset() {
  history_.clear();
  history_base_ = 0;
  input_total_ = 0;
  next_output_ = 0;
}

std::vector<std::int16_t> OutputResampler::process(const std::int16_t* pcm, std::size_t samples) {
  if (output_rate_ == 0) return {};
  if (passthrough_) return std::vector<std::int16_t>(pcm, pcm + samples);
  history_.reserve(history_.size() + samples);
  for (std::size_t i = 0; i < samples; ++i) {
    history_.push_back(static_cast<float>(pcm[i]));
  }
  input_total_ += samples;
  return emit(false);
}

std::vector<std::int16_t> OutputResampler::finish() {
  if (output_rate_ == 0 || passthrough_) return {};
  return emit(true);
}

std::vector<std::int16_t> OutputResampler::emit(bool final_flush) {
  const std::uint64_t kHalf = static_cast<std::uint64_t>(kHalfF);
  std::vector<std::int16_t> out;
  for (;;) {
    const std::uint64_t num = next_output_ * static_cast<std::uint64_t>(down_);
    const std::uint64_t centre = num / static_cast<std::uint64_t>(up_);
    // Mid-stream: whole window must be real (chunking then never changes any
    // sample value). Final: centres inside the stream flush, zero-extending.
    if (final_flush ? centre >= input_total_ : centre + kHalf > input_total_) break;
    const std::size_t phase = static_cast<std::size_t>(num % static_cast<std::uint64_t>(up_));
    const double* taps = taps_.data() + phase * kTaps;
    // Zero-extension at both edges: taps outside the consumed window are skipped.
    std::uint64_t first = centre + 1 > kHalf ? centre + 1 - kHalf : 0;
    if (first < history_base_) first = history_base_;
    const std::uint64_t last = std::min(centre + kHalf, input_total_);
    double acc = 0.0;
    for (std::uint64_t n = first; n < last; ++n) {
      const std::size_t i = static_cast<std::size_t>(n - (centre + 1 - kHalf));
      acc += taps[i] * static_cast<double>(history_[static_cast<std::size_t>(n - history_base_)]);
    }
    const double clamped = std::clamp(acc, -32768.0, 32767.0);
    out.push_back(static_cast<std::int16_t>(std::lround(clamped)));
    ++next_output_;
  }

  // Keep only inputs still reachable by future centres.
  const std::uint64_t next_num = next_output_ * static_cast<std::uint64_t>(down_);
  const std::uint64_t next_centre = next_num / static_cast<std::uint64_t>(up_);
  const std::uint64_t keep_from = next_centre + 1 > kHalf ? next_centre + 1 - kHalf : 0;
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

}  // namespace diis::tts
