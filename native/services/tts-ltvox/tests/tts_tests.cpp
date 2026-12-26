#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "engine.h"
#include "fake_engine.h"
#include "frame_ring.h"
#include "ring_layout.h"
#include "session.h"
#include "shared_ring.h"
#include "test_framework.h"

namespace {

using diis::audio::FrameHeader;
using diis::audio::FrameRing;
using diis::audio::SharedRing;
using diis::tts::FakeTtsEngine;
using diis::tts::OpenParams;
using diis::tts::SegmentRequest;
using diis::tts::SessionEvent;
using diis::tts::SessionState;
using diis::tts::SpeakResult;
using diis::tts::TtsSession;
using diis::tts::TtsEngineConfig;
using diis::tts::TtsPcmSink;
using diis::tts::ITtsEngine;

constexpr std::size_t kChunkBytes = 960 * sizeof(std::int16_t);

struct Recorder {
  std::vector<std::int16_t> samples;
  std::vector<std::size_t> callback_sizes;
  int abort_after = -1;  // return non-zero after this many callbacks
};

int record_sink(void* user, const std::int16_t* pcm, std::size_t samples) {
  auto* rec = static_cast<Recorder*>(user);
  if (rec->abort_after >= 0 && static_cast<int>(rec->callback_sizes.size()) >= rec->abort_after) {
    return -1;
  }
  rec->callback_sizes.push_back(samples);
  rec->samples.insert(rec->samples.end(), pcm, pcm + samples);
  return 0;
}

bool wait_until(const std::function<bool()>& cond, int timeout_ms = 5000) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  while (!cond()) {
    if (std::chrono::steady_clock::now() >= deadline) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return true;
}

OpenParams open_params(std::uint64_t epoch = 3) {
  OpenParams params;
  params.session_id = "s-test";
  params.epoch = epoch;
  return params;
}

SegmentRequest segment(std::string id, std::string text, bool is_final, std::uint64_t revision = 1) {
  SegmentRequest request;
  request.segment_id = std::move(id);
  request.text = std::move(text);
  request.is_final = is_final;
  request.revision = revision;
  return request;
}

// Engine stub whose synthesis fails with a fixed upstream code after emitting
// `chunks` callbacks; verifies the runtime error mapping.
class FailingEngine final : public ITtsEngine {
 public:
  FailingEngine(int rc, std::size_t callbacks) : rc_(rc), callbacks_(callbacks) {}
  bool init(const TtsEngineConfig&) override { return true; }
  int synthesize(const std::string&, int, int, TtsPcmSink sink, void* user,
                 diis::tts::TtsSynthStats*) override {
    std::int16_t block[diis::tts::kEngineCallbackSamples] = {};
    for (std::size_t i = 0; i < callbacks_; ++i) {
      if (sink(user, block, diis::tts::kEngineCallbackSamples) != 0) return -15;
    }
    return rc_;
  }
  diis::tts::EngineStats stats() const override { return {}; }
  std::string last_error() const override { return "injected"; }
  std::string name() const override { return "failing"; }

 private:
  int rc_;
  std::size_t callbacks_;
};

struct Consumed {
  std::vector<FrameHeader> headers;
  std::vector<std::vector<std::uint8_t>> payloads;
};

// Pops every currently-available frame with the frozen FrameRing consumer,
// proving the session's no-loss writer is layout-compatible with it.
void drain_ring(FrameRing& ring, Consumed& out) {
  for (;;) {
    FrameHeader header{};
    std::uint8_t payload[diis::audio::kMaxPayloadBytes];
    std::size_t len = 0;
    if (!ring.pop(header, payload, sizeof(payload), len)) break;
    out.headers.push_back(header);
    out.payloads.emplace_back(payload, payload + len);
  }
}

std::size_t chunk_count_for(std::size_t text_bytes) {
  const std::size_t samples = text_bytes * FakeTtsEngine::kSamplesPerByte;
  return (samples + 959) / 960;
}

TEST(fake_engine_output_shape) {
  FakeTtsEngine engine;
  TtsEngineConfig config;
  CHECK(engine.init(config));
  Recorder rec;
  diis::tts::TtsSynthStats stats {};
  const std::string text = "你好，DIIS。";  // 18 UTF-8 bytes
  CHECK_EQ(engine.synthesize(text, 1, 1, &record_sink, &rec, &stats), 0);
  CHECK_EQ(stats.samples, text.size() * FakeTtsEngine::kSamplesPerByte);
  CHECK_EQ(stats.samples, rec.samples.size());
  // 200-sample callbacks, last one may be shorter.
  for (std::size_t i = 0; i + 1 < rec.callback_sizes.size(); ++i) {
    CHECK_EQ(rec.callback_sizes[i], diis::tts::kEngineCallbackSamples);
  }
  CHECK(rec.callback_sizes.back() <= diis::tts::kEngineCallbackSamples);
  // Sink abort surfaces the upstream -15.
  Recorder aborting;
  aborting.abort_after = 1;
  CHECK_EQ(engine.synthesize(text, 1, 1, &record_sink, &aborting, nullptr), -15);
  CHECK_EQ(engine.synthesize("", 1, 1, &record_sink, &rec, nullptr), -5);
  CHECK_EQ(engine.name(), std::string("fake"));
}

TEST(ring_layout_matches_frame_ring_abi) {
  const auto layout = diis::tts::current_ring_layout();
  CHECK_EQ(layout.ctrl_size, sizeof(diis::audio::RingControl));
  CHECK_EQ(layout.slot_bytes, sizeof(diis::audio::FrameSlot));
  CHECK_EQ(layout.seq_offset, offsetof(diis::audio::FrameSlot, seq));
  CHECK_EQ(layout.payload_offset, offsetof(diis::audio::FrameSlot, payload));
  diis::ipc::JsonObject body;
  diis::tts::write_ring_layout(layout, body);
  CHECK(body.count("ctrl_write_pos") == 1);
  CHECK(body.count("ctrl_read_pos") == 1);
  CHECK(body.count("h_payload_bytes") == 1);
}

TEST(final_segment_emits_chunks_then_one_segment_done) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(64);
  CHECK(session.attach_ring(std::move(ring), 64, 1, error));

  const std::string text(20, 'x');  // 3200 samples -> 4 chunks (tail 320)
  CHECK(session.speak(segment("g1", text, true), error) == SpeakResult::Accepted);
  session.start_pending_job();

  std::vector<SessionEvent> events;
  const bool done = wait_until([&] {
    for (auto& event : session.drain_events()) events.push_back(std::move(event));
    return !events.empty() && events.back().kind == SessionEvent::Kind::SegmentDone;
  });
  CHECK(done);

  std::size_t audio = 0;
  std::uint64_t expected_chunk = 0;
  for (const auto& event : events) {
    if (event.kind != SessionEvent::Kind::AudioReady) continue;
    CHECK_EQ(event.chunk_index, expected_chunk++);
    CHECK_EQ(event.segment_id, std::string("g1"));
    CHECK_EQ(event.revision, std::uint64_t{1});
    CHECK_EQ(event.epoch, std::uint64_t{3});
    CHECK(event.byte_length > 0 && event.byte_length <= kChunkBytes);
    CHECK(event.byte_length % 2 == 0);
    audio += 1;
  }
  CHECK_EQ(audio, chunk_count_for(text.size()));
  const std::size_t done_count = static_cast<std::size_t>(std::count_if(
      events.begin(), events.end(),
      [](const SessionEvent& e) { return e.kind == SessionEvent::Kind::SegmentDone; }));
  CHECK_EQ(done_count, std::size_t{1});
  CHECK_EQ(static_cast<std::size_t>(std::count_if(
               events.begin(), events.end(),
               [](const SessionEvent& e) { return e.kind == SessionEvent::Kind::Error; })),
           std::size_t{0});
  CHECK(session.state() == SessionState::COMPLETE);
  const auto stats = session.stats();
  CHECK_EQ(stats.speak_accepted_count, std::uint64_t{1});
  CHECK_EQ(stats.segment_done_count, std::uint64_t{1});
  CHECK_EQ(stats.error_count, std::uint64_t{0});
}

TEST(ring_frames_follow_seqlock_and_match_advertised_bytes) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(64);
  // The FrameRing consumer view keeps the same in-process mapping after the
  // SharedRing handle moves into the session; pop runs the frozen seqlock path.
  FrameRing consumer(ring.region, 64);
  CHECK(session.attach_ring(std::move(ring), 64, 7, error));

  const std::string text(20, 'y');  // 3200 samples -> 960,960,960,320
  CHECK(session.speak(segment("g2", text, true), error) == SpeakResult::Accepted);
  session.start_pending_job();

  std::vector<SessionEvent> events;
  Consumed consumed;
  const bool finished = wait_until([&] {
    for (auto& event : session.drain_events()) events.push_back(std::move(event));
    if (!events.empty() && events.back().kind == SessionEvent::Kind::SegmentDone) {
      return true;
    }
    return false;
  });
  CHECK(finished);
  // Consumer side: pop through the frozen FrameRing semantics.
  // The session never advanced read_pos, so pop starts at 0.
  drain_ring(consumer, consumed);
  std::size_t audio_events = 0;
  for (const auto& event : events) {
    if (event.kind != SessionEvent::Kind::AudioReady) continue;
    ++audio_events;
  }
  CHECK_EQ(consumed.headers.size(), audio_events);
  std::uint64_t sample_cursor = 0;
  std::size_t total_bytes = 0;
  for (std::size_t i = 0; i < consumed.headers.size(); ++i) {
    const auto& header = consumed.headers[i];
    CHECK_EQ(header.generation, std::uint64_t{7});
    CHECK_EQ(header.sequence, i);
    CHECK_EQ(header.start_sample, sample_cursor);
    CHECK_EQ(header.end_sample, sample_cursor + header.payload_bytes / 2);
    CHECK_EQ(header.sample_rate, 16000U);
    CHECK_EQ(static_cast<int>(header.channels), 1);
    CHECK(header.format == diis::audio::AudioFormat::S16LE);
    CHECK_EQ(header.payload_bytes, consumed.payloads[i].size());
    total_bytes += header.payload_bytes;
    sample_cursor = header.end_sample;
  }
  CHECK_EQ(sample_cursor, text.size() * FakeTtsEngine::kSamplesPerByte);
  CHECK_EQ(total_bytes, text.size() * FakeTtsEngine::kSamplesPerByte * sizeof(std::int16_t));
  CHECK_EQ(consumer.dropped(), std::uint64_t{0});
}

TEST(final_false_segment_streams_audio_without_segment_done) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(64);
  CHECK(session.attach_ring(std::move(ring), 64, 1, error));

  const std::string text(20, 'z');
  CHECK(session.speak(segment("g3", text, false), error) == SpeakResult::Accepted);
  session.start_pending_job();

  const std::size_t expected_chunks = chunk_count_for(text.size());
  CHECK(wait_until([&] { return session.stats().audio_chunk_count >= expected_chunks; }));
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  const auto stats = session.stats();
  CHECK_EQ(stats.audio_chunk_count, expected_chunks);
  CHECK_EQ(stats.segment_done_count, std::uint64_t{0});
  CHECK_EQ(stats.error_count, std::uint64_t{0});
  auto events = session.drain_events();
  const std::size_t done_events = static_cast<std::size_t>(std::count_if(
      events.begin(), events.end(),
      [](const SessionEvent& e) { return e.kind == SessionEvent::Kind::SegmentDone; }));
  CHECK_EQ(done_events, std::size_t{0});
  CHECK(session.state() == SessionState::GENERATING);
}

TEST(second_speak_is_unsupported_until_queue_slice) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(64);
  CHECK(session.attach_ring(std::move(ring), 64, 1, error));
  CHECK(session.speak(segment("g1", std::string(20, 'a'), true), error) == SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().segment_done_count >= 1; }));
  CHECK(session.speak(segment("g2", std::string(20, 'b'), true), error) == SpeakResult::Unsupported);
  CHECK(!error.empty());
}

TEST(speak_validation_guards) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  // Before open.
  CHECK(session.speak(segment("g", "x", true), error) == SpeakResult::Invalid);
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  // Before ring.
  CHECK(session.speak(segment("g", "x", true), error) == SpeakResult::Invalid);
  SharedRing ring = diis::audio::create_shared_ring(16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  // Empty segment_id / zero revision / empty text.
  CHECK(session.speak(segment("", "x", true), error) == SpeakResult::Invalid);
  CHECK(session.speak(segment("g", "x", true, 0), error) == SpeakResult::Invalid);
  CHECK(session.speak(segment("g", "", true), error) == SpeakResult::Invalid);
  // Reserved upstream voice tags.
  CHECK(session.speak(segment("g", "[02]你好", true), error) == SpeakResult::Invalid);
  // Ordinary brackets are plain text (docs/20 §声线标签拦截).
  CHECK(session.speak(segment("g", "[提示]你好", true), error) == SpeakResult::Accepted);
}

TEST(open_accepts_the_negotiated_format_set) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  for (const int rate : {16000, 24000, 48000}) {
    TtsSession session(&engine);
    std::string error;
    OpenParams params = open_params();
    params.sample_rate = rate;
    CHECK(session.open(params, error) == diis::tts::OpenResult::Ok);
  }
}

TEST(open_rejects_unsupported_format_and_language) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  {
    TtsSession session(&engine);
    std::string error;
    OpenParams params = open_params();
    params.sample_rate = 32000;  // outside {16k,24k,48k} (issue #61)
    CHECK(session.open(params, error) == diis::tts::OpenResult::Unsupported);
  }
  {
    TtsSession session(&engine);
    std::string error;
    OpenParams params = open_params();
    params.sample_rate = 44100;
    CHECK(session.open(params, error) == diis::tts::OpenResult::Unsupported);
  }
  {
    TtsSession session(&engine);
    std::string error;
    OpenParams params = open_params();
    params.channels = 2;
    CHECK(session.open(params, error) == diis::tts::OpenResult::Unsupported);
  }
  {
    TtsSession session(&engine);
    std::string error;
    OpenParams params = open_params();
    params.format = "f32le";
    CHECK(session.open(params, error) == diis::tts::OpenResult::Unsupported);
  }
  {
    TtsSession session(&engine);
    std::string error;
    OpenParams params = open_params();
    params.language = "fr-FR";
    CHECK(session.open(params, error) == diis::tts::OpenResult::Unsupported);
  }
}

TEST(full_ring_pauses_writer_and_never_overwrites_unread_slots) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(4);
  FrameRing consumer(ring.region, 4);
  CHECK(session.attach_ring(std::move(ring), 4, 1, error));

  const std::string text(40, 'q');  // 6400 samples -> 7 chunks > capacity 4
  CHECK(session.speak(segment("g1", text, true), error) == SpeakResult::Accepted);
  session.start_pending_job();

  // Writer must stall after 4 slots while nobody consumes.
  CHECK(wait_until([&] { return session.stats().ring_backpressure_count > 0; }));
  CHECK_EQ(consumer.size(), std::uint64_t{4});

  Consumed consumed;
  const std::size_t expected = chunk_count_for(text.size());
  CHECK(wait_until([&] {
    drain_ring(consumer, consumed);
    return consumed.headers.size() == expected;
  }));
  CHECK(wait_until([&] { return session.stats().segment_done_count >= 1; }));
  CHECK_EQ(consumer.dropped(), std::uint64_t{0});  // no-loss: zero overwrites
  std::size_t total_bytes = 0;
  for (const auto& header : consumed.headers) total_bytes += header.payload_bytes;
  CHECK_EQ(total_bytes, text.size() * FakeTtsEngine::kSamplesPerByte * sizeof(std::int16_t));
}

TEST(engine_failure_emits_single_error_and_fails_session) {
  FailingEngine engine(-14, 1);
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  CHECK(session.speak(segment("g1", std::string(20, 'f'), true), error) == SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().error_count >= 1; }));
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  const auto stats = session.stats();
  CHECK_EQ(stats.error_count, std::uint64_t{1});
  CHECK_EQ(stats.segment_done_count, std::uint64_t{0});
  auto events = session.drain_events();
  const std::size_t errors = static_cast<std::size_t>(std::count_if(
      events.begin(), events.end(),
      [](const SessionEvent& e) { return e.kind == SessionEvent::Kind::Error; }));
  CHECK_EQ(errors, std::size_t{1});
  CHECK(session.state() == SessionState::FAILED);
  // speak on a FAILED session is refused.
  CHECK(session.speak(segment("g2", std::string(4, 'f'), true), error) == SpeakResult::Invalid);
}

TEST(close_during_stalled_publish_leaves_no_events_and_joins) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(4);
  CHECK(session.attach_ring(std::move(ring), 4, 1, error));
  const std::string text(4000, 'w');  // far more than 4 slots
  CHECK(session.speak(segment("g1", text, true), error) == SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().ring_backpressure_count > 0; }));
  session.close();
  auto events = session.drain_events();
  const std::size_t terminals = static_cast<std::size_t>(std::count_if(
      events.begin(), events.end(), [](const SessionEvent& e) {
        return e.kind == SessionEvent::Kind::SegmentDone || e.kind == SessionEvent::Kind::Error;
      }));
  CHECK_EQ(terminals, std::size_t{0});
  CHECK(session.state() == SessionState::CLOSED);
}

TEST(error_code_mapping_table) {
  CHECK(std::strcmp(diis::tts::map_engine_error(-15).code, "UNAVAILABLE") == 0);
  CHECK(diis::tts::map_engine_error(-15).retryable);
  CHECK(std::strcmp(diis::tts::map_engine_error(-14).code, "UNAVAILABLE") == 0);
  CHECK(!diis::tts::map_engine_error(-14).retryable);
  CHECK(std::strcmp(diis::tts::map_engine_error(-1).code, "INVALID_ARGUMENT") == 0);
  CHECK(std::strcmp(diis::tts::map_engine_error(-2).code, "INVALID_ARGUMENT") == 0);
  CHECK(std::strcmp(diis::tts::map_engine_error(-4).code, "INVALID_ARGUMENT") == 0);
  CHECK(std::strcmp(diis::tts::map_engine_error(-5).code, "INVALID_ARGUMENT") == 0);
  CHECK(std::strcmp(diis::tts::map_engine_error(-8).code, "INVALID_ARGUMENT") == 0);
  CHECK(std::strcmp(diis::tts::map_engine_error(-3).code, "UNAVAILABLE") == 0);
  CHECK(std::strcmp(diis::tts::map_engine_error(-11).code, "UNAVAILABLE") == 0);
}

TEST(voice_number_mapping) {
  CHECK_EQ(diis::tts::voice_number("ltvox-01"), 1);
  CHECK_EQ(diis::tts::voice_number("ltvox-02"), 2);
  CHECK_EQ(diis::tts::voice_number("ltvox-03"), 3);
  CHECK_EQ(diis::tts::voice_number("unknown"), 1);
}

}  // namespace

int main() { return diis::test::run_all(); }
