// OutputResampler unit tests (issue #61): spectral conservation through the
// 24k/48k service-exit upsampling, determinism, chunk-boundary invariance and
// the session-level negotiated-format publish. E3 sandbox assertions only.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "engine.h"
#include "fake_engine.h"
#include "frame_ring.h"
#include "resampler.h"
#include "session.h"
#include "shared_ring.h"
#include "test_framework.h"

namespace {

using diis::audio::FrameHeader;
using diis::audio::FrameRing;
using diis::audio::SharedRing;
using diis::tts::FakeTtsEngine;
using diis::tts::OpenParams;
using diis::tts::OutputResampler;
using diis::tts::SegmentRequest;
using diis::tts::SessionEvent;
using diis::tts::SpeakResult;
using diis::tts::TtsEngineConfig;
using diis::tts::TtsSession;

constexpr double kPi = 3.14159265358979323846;

// Non-integer-cycle 997 Hz sine over 15001 samples at 16 kHz: 934.47 cycles,
// neither the sample period nor the window length lands on integer cycles
// (issue-61: 非整周期规避窗口泄漏假象).
constexpr double kToneHz = 997.0;
constexpr int kToneAmp = 12000;
constexpr std::size_t kToneSamples = 15001;

std::vector<std::int16_t> make_sine(std::size_t n) {
  std::vector<std::int16_t> out;
  out.reserve(n);
  for (std::size_t i = 0; i < n; ++i) {
    const double v = kToneAmp * std::sin(2.0 * kPi * kToneHz * static_cast<double>(i) / 16000.0);
    out.push_back(static_cast<std::int16_t>(std::lround(v)));
  }
  return out;
}

// Hann-windowed Goertzel scan: peak single-frequency amplitude estimate of
// `x` (sample rate `fs`) inside [f_lo, f_hi], plus the peak frequency. The
// 0.5 Hz step keeps scalloping loss under 0.01 dB for this window length.
struct TonePeak {
  double amp = 0.0;
  double freq = 0.0;
};

TonePeak scan_tone(const std::vector<std::int16_t>& x, double fs, double f_lo, double f_hi) {
  const std::size_t n = x.size();
  TonePeak peak;
  if (n < 8) return peak;
  std::vector<double> w(n);
  double wsum = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    w[i] = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(n - 1));
    wsum += w[i];
  }
  for (double f = f_lo; f <= f_hi; f += 0.5) {
    const double step = 2.0 * kPi * f / fs;
    double re = 0.0;
    double im = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
      const double a = static_cast<double>(x[i]) * w[i];
      re += a * std::cos(step * static_cast<double>(i));
      im -= a * std::sin(step * static_cast<double>(i));
    }
    const double amp = 2.0 * std::sqrt(re * re + im * im) / wsum;
    if (amp > peak.amp) {
      peak.amp = amp;
      peak.freq = f;
    }
  }
  return peak;
}

std::vector<std::int16_t> run_chunks(OutputResampler& rs, const std::vector<std::int16_t>& in,
                                     std::size_t chunk) {
  std::vector<std::int16_t> out;
  for (std::size_t off = 0; off < in.size(); off += chunk) {
    const std::size_t take = std::min(chunk, in.size() - off);
    auto part = rs.process(in.data() + off, take);
    out.insert(out.end(), part.begin(), part.end());
  }
  auto tail = rs.finish();
  out.insert(out.end(), tail.begin(), tail.end());
  return out;
}

// ceil(N * up / down) — the exact output length the documented boundary
// strategy promises (resampler.h header comment).
std::size_t expected_outputs(std::size_t in, int up, int down) {
  return (in * static_cast<std::size_t>(up) + static_cast<std::size_t>(down) - 1) /
         static_cast<std::size_t>(down);
}

OpenParams open_params(int rate) {
  OpenParams params;
  params.session_id = "s-resample";
  params.epoch = 4;
  params.sample_rate = rate;
  return params;
}

}  // namespace

TEST(resampler_configure_rejects_rates_outside_the_negotiated_set) {
  OutputResampler rs;
  std::string error;
  CHECK(!rs.configure(32000, &error));
  CHECK(!rs.configure(44100, &error));
  CHECK(!rs.configure(8000, &error));
  CHECK(!rs.configure(24001, &error));
  CHECK(rs.configure(16000, &error));
  CHECK(rs.passthrough());
  CHECK(rs.configure(24000, &error));
  CHECK(!rs.passthrough());
  CHECK(rs.configure(48000, &error));
  CHECK(!rs.passthrough());
}

TEST(resampler_16k_passthrough_is_bit_exact) {
  OutputResampler rs;
  CHECK(rs.configure(16000));
  const auto in = make_sine(kToneSamples);
  auto out = run_chunks(rs, in, 200);  // engine callback granularity
  CHECK_EQ(out.size(), in.size());
  CHECK(std::memcmp(out.data(), in.data(), in.size() * sizeof(std::int16_t)) == 0);
  CHECK(rs.finish().empty());  // pass-through flush emits nothing extra
}

TEST(resampler_is_deterministic_and_chunk_invariant) {
  const auto in = make_sine(kToneSamples);
  for (const int rate : {24000, 48000}) {
    OutputResampler a;
    CHECK(a.configure(rate));
    OutputResampler b;
    CHECK(b.configure(rate));
    OutputResampler c;
    CHECK(c.configure(rate));
    const auto by_200 = run_chunks(a, in, 200);
    auto monolithic = b.process(in.data(), in.size());
    const auto mono_tail = b.finish();
    monolithic.insert(monolithic.end(), mono_tail.begin(), mono_tail.end());
    const auto by_7 = run_chunks(c, in, 7);  // ragged split, ignores frame alignment
    CHECK_EQ(by_200.size(), monolithic.size());
    CHECK(std::memcmp(by_200.data(), monolithic.data(),
                      monolithic.size() * sizeof(std::int16_t)) == 0);
    CHECK_EQ(by_7.size(), monolithic.size());
    CHECK(std::memcmp(by_7.data(), monolithic.data(),
                      monolithic.size() * sizeof(std::int16_t)) == 0);
    // Second run of the same input is byte-identical (determinism criterion).
    OutputResampler d;
    CHECK(d.configure(rate));
    const auto again = run_chunks(d, in, 200);
    CHECK_EQ(again.size(), by_200.size());
    CHECK(std::memcmp(again.data(), by_200.data(), by_200.size() * sizeof(std::int16_t)) == 0);
  }
}

TEST(resampler_reset_clears_phase_state_between_streams) {
  const auto in = make_sine(1200);
  OutputResampler a;
  CHECK(a.configure(24000));
  const auto first = run_chunks(a, in, 200);
  a.reset();
  const auto second = run_chunks(a, in, 200);
  CHECK_EQ(first.size(), second.size());
  CHECK(std::memcmp(first.data(), second.data(), first.size() * sizeof(std::int16_t)) == 0);
}

TEST(resampler_24k_conserves_tone_and_rejects_images) {
  const auto in = make_sine(kToneSamples);
  OutputResampler rs;
  CHECK(rs.configure(24000));
  const auto out = run_chunks(rs, in, 200);

  // No变速: exact ceil(N*3/2) samples, i.e. duration ratio = L/M within the
  // 0.5% internal target (here: < 1 sample of error).
  CHECK_EQ(out.size(), expected_outputs(kToneSamples, 3, 2));
  const double dur_err = std::abs(static_cast<double>(out.size()) /
                                      (static_cast<double>(kToneSamples) * 1.5) - 1.0);
  CHECK(dur_err <= 0.005);

  // Trim the documented zero-extension ramp edges before measuring.
  const std::size_t trim = 48 * 3 / 2 + 24;
  std::vector<std::int16_t> body(out.begin() + static_cast<std::ptrdiff_t>(trim),
                                 out.end() - static_cast<std::ptrdiff_t>(trim));
  const TonePeak main = scan_tone(body, 24000.0, kToneHz - 60.0, kToneHz + 60.0);
  CHECK(std::abs(main.freq - kToneHz) <= 3.0);  // pitch preserved (no respeed)
  const double rel = main.amp / static_cast<double>(kToneAmp);
  CHECK(rel >= 0.98 && rel <= 1.02);            // amplitude preserved

  // Image band: 16k-rate images fold to 16000-997=15003 -> 24000-15003=8997 Hz
  // and neighbours; everything above the 7.2 kHz cutoff must stay quiet.
  const TonePeak image = scan_tone(body, 24000.0, 7500.0, 11800.0);
  CHECK(image.amp < 0.02 * main.amp);
}

TEST(resampler_48k_conserves_tone_and_rejects_images) {
  const auto in = make_sine(kToneSamples);
  OutputResampler rs;
  CHECK(rs.configure(48000));
  const auto out = run_chunks(rs, in, 200);

  CHECK_EQ(out.size(), expected_outputs(kToneSamples, 3, 1));
  const double dur_err = std::abs(static_cast<double>(out.size()) /
                                      (static_cast<double>(kToneSamples) * 3.0) - 1.0);
  CHECK(dur_err <= 0.005);

  const std::size_t trim = 48 * 3 + 24;
  std::vector<std::int16_t> body(out.begin() + static_cast<std::ptrdiff_t>(trim),
                                 out.end() - static_cast<std::ptrdiff_t>(trim));
  const TonePeak main = scan_tone(body, 48000.0, kToneHz - 60.0, kToneHz + 60.0);
  CHECK(std::abs(main.freq - kToneHz) <= 3.0);
  const double rel = main.amp / static_cast<double>(kToneAmp);
  CHECK(rel >= 0.98 && rel <= 1.02);

  // Folded images of the 997 Hz tone at 48k: 16000-997=15003, 16000+997=16997;
  // all image energy above the 7.2 kHz cutoff must stay quiet.
  const TonePeak image = scan_tone(body, 48000.0, 7500.0, 23800.0);
  CHECK(image.amp < 0.02 * main.amp);
}

TEST(resampler_duration_error_within_half_percent_on_short_streams) {
  // Short odd-length streams stress the ceil() edge (worst relative error).
  OutputResampler rs24, rs48;
  CHECK(rs24.configure(24000));
  CHECK(rs48.configure(48000));
  for (std::size_t n : {std::size_t{1}, std::size_t{160}, std::size_t{200}, std::size_t{333},
                        std::size_t{1600}}) {
    const auto in = make_sine(n);
    OutputResampler a;
    CHECK(a.configure(24000));
    auto o24 = a.process(in.data(), in.size());
    {
      auto t = a.finish();
      o24.insert(o24.end(), t.begin(), t.end());
    }
    CHECK_EQ(o24.size(), expected_outputs(n, 3, 2));
    // Absolute edge error is always < 1 output sample; the relative 0.5%
    // internal target holds for any stream of at least one callback (issue #61).
    CHECK(std::abs(static_cast<double>(o24.size()) - static_cast<double>(n) * 1.5) < 1.0);
    if (n >= 160) {
      CHECK(std::abs(static_cast<double>(o24.size()) / (static_cast<double>(n) * 1.5) - 1.0) <=
            0.005);
    }
    OutputResampler b;
    CHECK(b.configure(48000));
    auto o48 = b.process(in.data(), in.size());
    {
      auto t = b.finish();
      o48.insert(o48.end(), t.begin(), t.end());
    }
    CHECK_EQ(o48.size(), expected_outputs(n, 3, 1));
    CHECK(std::abs(static_cast<double>(o48.size()) - static_cast<double>(n) * 3.0) < 1.0);
    if (n >= 160) {
      CHECK(std::abs(static_cast<double>(o48.size()) / (static_cast<double>(n) * 3.0) - 1.0) <=
            0.005);
    }
  }
  (void)rs24;
  (void)rs48;
}

// Session-level: negotiated 48k reaches the ring as 48 kHz headers, 1920-byte
// chunks (960 output samples) with an even-byte tail, chunk_index ascending,
// and total bytes = ceil(input*3)*2 (200-sample sink granularity stays s16le
// aligned across chunk boundaries).
TEST(session_publishes_resampled_48k_chunks_with_aligned_bytes) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(48000), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(64);
  FrameRing consumer(ring.region, 64);
  CHECK(session.attach_ring(std::move(ring), 64, 2, error));

  const std::string text(20, 'z');  // 3200 input samples -> 9600 output
  CHECK(session.speak(SegmentRequest{"g1", 1, text, true}, error) == SpeakResult::Accepted);
  session.start_pending_job();

  std::vector<SessionEvent> events;
  const bool finished = [&] {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline) {
      for (auto& event : session.drain_events()) events.push_back(std::move(event));
      if (!events.empty() && events.back().kind == SessionEvent::Kind::SegmentDone) return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
  }();
  CHECK(finished);

  std::uint64_t expected_chunk = 0;
  std::size_t audio_events = 0;
  std::size_t advertised_bytes = 0;
  for (const auto& event : events) {
    if (event.kind != SessionEvent::Kind::AudioReady) continue;
    ++audio_events;
    CHECK_EQ(event.chunk_index, expected_chunk++);
    CHECK(event.byte_length > 0 && event.byte_length <= 1920);
    CHECK(event.byte_length % 2 == 0);  // even bytes / s16le aligned
    advertised_bytes += event.byte_length;
  }
  CHECK(audio_events >= 5);  // 9600 output samples >= 5 full 960-sample chunks

  std::size_t popped = 0;
  std::size_t popped_bytes = 0;
  std::uint64_t cursor = 0;
  for (;;) {
    FrameHeader header {};
    std::uint8_t payload[diis::audio::kMaxPayloadBytes];
    std::size_t len = 0;
    if (!consumer.pop(header, payload, sizeof(payload), len)) break;
    (void)payload;
    CHECK_EQ(len, header.payload_bytes);
    CHECK_EQ(header.sample_rate, 48000U);
    CHECK_EQ(static_cast<int>(header.channels), 1);
    CHECK(header.format == diis::audio::AudioFormat::S16LE);
    CHECK_EQ(header.sequence, popped);
    CHECK_EQ(header.start_sample, cursor);
    CHECK_EQ(header.end_sample, cursor + header.payload_bytes / 2);
    cursor = header.end_sample;
    // Full chunks carry exactly 960 output samples (1920 B); only the tail
    // may be shorter (docs/20 §分块粒度与序号).
    if (popped + 1 < audio_events) CHECK_EQ(header.payload_bytes, std::uint32_t{1920});
    popped_bytes += header.payload_bytes;
    ++popped;
  }
  CHECK_EQ(popped, audio_events);
  CHECK_EQ(popped_bytes, advertised_bytes);
  CHECK_EQ(popped_bytes, expected_outputs(text.size() * FakeTtsEngine::kSamplesPerByte, 3, 1) *
                             sizeof(std::int16_t));
}
