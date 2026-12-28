#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <functional>
#include <mutex>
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
using diis::tts::EndResult;
using diis::tts::EngineStats;
using diis::tts::kEngineCallbackSamples;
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

std::int64_t elapsed_ms(const std::chrono::steady_clock::time_point& from) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                               from)
      .count();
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

// Engine that parks inside synthesize until released, so a test can observe the
// in-flight window deterministically (issue #57 revision-abort evidence).
class GateEngine final : public ITtsEngine {
 public:
  bool init(const TtsEngineConfig&) override { return true; }
  int synthesize(const std::string&, int, int, TtsPcmSink sink, void* user,
                 diis::tts::TtsSynthStats*) override {
    {
      std::unique_lock<std::mutex> lock(mutex_);
      calls_ += 1;
      cv_.notify_all();
      cv_.wait(lock, [this] { return released_; });
    }
    std::int16_t block[kEngineCallbackSamples] = {};
    // 5 x 200 samples = 1000: one committed 960-sample chunk plus an 80 tail.
    for (int i = 0; i < 5; ++i) {
      if (sink(user, block, kEngineCallbackSamples) != 0) return -15;
    }
    return 0;
  }
  EngineStats stats() const override { return {}; }
  std::string last_error() const override { return "gated"; }
  std::string name() const override { return "gate"; }

  bool wait_calls(int expected) {
    std::unique_lock<std::mutex> lock(mutex_);
    return cv_.wait_for(lock, std::chrono::seconds(5),
                        [this, expected] { return calls_ >= expected; });
  }
  void release() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      released_ = true;
    }
    cv_.notify_all();
  }

 private:
  std::mutex mutex_;
  std::condition_variable cv_;
  bool released_ = false;
  int calls_ = 0;
};

// Drains service events and ring payloads until the predicate holds; popping the
// ring keeps the no-loss writer from stalling mid-scenario.
bool pump(TtsSession& session, FrameRing& ring, std::vector<SessionEvent>& events,
          const std::function<bool(const std::vector<SessionEvent>&)>& done, int timeout_ms = 8000) {
  Consumed consumed;
  return wait_until(
      [&] {
        for (auto& event : session.drain_events()) events.push_back(std::move(event));
        drain_ring(ring, consumed);
        return done(events);
      },
      timeout_ms);
}

std::size_t count_audio(const std::vector<SessionEvent>& events, const std::string& segment_id,
                        std::uint64_t revision) {
  return static_cast<std::size_t>(std::count_if(events.begin(), events.end(),
                                                [&](const SessionEvent& event) {
                                                  return event.kind ==
                                                             SessionEvent::Kind::AudioReady &&
                                                         event.segment_id == segment_id &&
                                                         event.revision == revision;
                                                }));
}

std::size_t count_done(const std::vector<SessionEvent>& events, const std::string& segment_id,
                       std::uint64_t revision) {
  return static_cast<std::size_t>(std::count_if(events.begin(), events.end(),
                                                [&](const SessionEvent& event) {
                                                  return event.kind ==
                                                             SessionEvent::Kind::SegmentDone &&
                                                         event.segment_id == segment_id &&
                                                         event.revision == revision;
                                                }));
}

std::size_t count_kind(const std::vector<SessionEvent>& events, SessionEvent::Kind kind) {
  return static_cast<std::size_t>(std::count_if(
      events.begin(), events.end(),
      [&](const SessionEvent& event) { return event.kind == kind; }));
}

// TEST-TTS-005 (E3) · `-15` arrives **after** the session cancel flag is set: the
// bridge must classify it as a normal cancellation (CANCELLED terminal, no `error`,
// no queued work left). The injected fault parks inside the engine, so the ordering
// is forced rather than timed (docs/20 §取消与 -15 区分映射 branch 1, DEC-P5-005).
TEST(cancel_during_synthesis_classifies_minus15_as_cancellation) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  engine.armSinkErrorAfterChunks(6);  // 6 x 200 samples => one committed 960-sample chunk
  engine.armSinkFaultHold(-1);        // park at the fault point until the test releases
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  FrameRing consumer(ring.region, 16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  CHECK(session.speak(segment("race", std::string(40, 'r'), true), error) == SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(engine.waitSinkFaultParked(5000));  // the engine is inside synthesize, live

  session.cancel();
  CHECK(session.state() == SessionState::CANCELLED);  // GENERATING -> CANCELLED edge
  const std::uint64_t chunks_at_cancel = session.stats().audio_chunk_count;
  CHECK_EQ(chunks_at_cancel, std::uint64_t{1});
  engine.releaseSinkFault();  // only now the -15 comes back, after the cancel flag
  CHECK(wait_until([&] { return engine.sinkFaultCount() == 1; }));
  std::this_thread::sleep_for(std::chrono::milliseconds(60));

  const auto stats = session.stats();
  CHECK_EQ(stats.audio_chunk_count, chunks_at_cancel);  // zero later blocks (TEST-TTS-005)
  CHECK(engine.sinkFaultCount() == 1);           // upstream really returned -15
  CHECK_EQ(stats.error_count, std::uint64_t{0});  // ... and it was never an error
  CHECK_EQ(stats.sink_fault_count, std::uint64_t{0});
  CHECK_EQ(stats.segment_done_count, std::uint64_t{0});
  CHECK_EQ(stats.cancel_count, std::uint64_t{1});
  CHECK_EQ(stats.queued_segment_count, std::uint64_t{0});
  const auto events = session.drain_events();
  CHECK_EQ(count_kind(events, SessionEvent::Kind::Error), std::size_t{0});
  CHECK_EQ(count_kind(events, SessionEvent::Kind::SegmentDone), std::size_t{0});
  CHECK_EQ(count_kind(events, SessionEvent::Kind::Ended), std::size_t{0});
  CHECK(session.state() == SessionState::CANCELLED);  // terminal never rewritten
  // CANCELLED is unrecoverable: any re-submission is refused.
  CHECK(session.speak(segment("late", std::string(4, 'l'), true), error) == SpeakResult::Invalid);
  CHECK_EQ(consumer.dropped(), std::uint64_t{0});
}

// TEST-TTS-005 (E3) · `-15` returned a moment **before** the cancel: the session was
// live at the classification point, so it is a real Sink/engine fault and must be
// reported as exactly one `error {UNAVAILABLE, retryable:true}` into FAILED; the
// cancel that follows is a no-op and must not add a second terminal (branch 3).
TEST(sink_fault_before_cancel_keeps_failed_terminal_unique) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  engine.armSinkErrorAfterChunks(1);
  engine.armSinkFaultHold(-1);
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  FrameRing consumer(ring.region, 16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  CHECK(session.speak(segment("race", std::string(40, 'r'), true), error) == SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(engine.waitSinkFaultParked(5000));

  engine.releaseSinkFault();  // the -15 surfaces while the session is live
  CHECK(wait_until([&] { return session.stats().error_count >= 1; }));
  CHECK(session.state() == SessionState::FAILED);
  const auto events_before = session.drain_events();
  CHECK_EQ(count_kind(events_before, SessionEvent::Kind::Error), std::size_t{1});
  bool unavailable_retryable = false;
  for (const auto& event : events_before) {
    if (event.kind != SessionEvent::Kind::Error) continue;
    unavailable_retryable = event.error_code == "UNAVAILABLE" && event.retryable;
  }
  CHECK(unavailable_retryable);

  // cancel() right after the fault: session-close operation, no new terminal.
  session.cancel();
  session.cancel();
  std::this_thread::sleep_for(std::chrono::milliseconds(40));
  const auto after = session.drain_events();
  CHECK_EQ(after.size(), std::size_t{0});
  CHECK(session.state() == SessionState::FAILED);  // FAILED terminal preserved
  CHECK_EQ(session.stats().error_count, std::uint64_t{1});
  CHECK_EQ(session.stats().sink_fault_count, std::uint64_t{1});
  CHECK_EQ(session.stats().segment_done_count, std::uint64_t{0});
  CHECK(session.speak(segment("late", std::string(4, 'l'), true), error) == SpeakResult::Invalid);
}

// TEST-TTS-005 (E3) · non-cancel `-15` with no cancel at all → single
// `error {UNAVAILABLE, retryable:true}`, FAILED, queued segments never run.
TEST(non_cancel_sink_fault_maps_to_unavailable_and_stops_the_queue) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  engine.armSinkErrorAfterChunks(2);
  // The worker starts in attach_ring(); if it runs f1 to the injected fault before
  // f2 is submitted the session is already FAILED and speak(f2) is legitimately
  // rejected. Park inside f1's first callback so both submissions are ordered
  // deterministically ahead of the terminal fault.
  engine.armSinkHoldAtCallback(0);
  engine.armSinkFaultHold(-1);
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  FrameRing consumer(ring.region, 16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  CHECK(session.speak(segment("f1", std::string(40, 'a'), true), error) == SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(engine.waitSinkFaultParked(5000));
  CHECK(session.speak(segment("f2", std::string(40, 'b'), true), error) == SpeakResult::Accepted);
  engine.releaseSinkFault();
  CHECK(wait_until([&] { return session.stats().error_count >= 1; }));
  std::this_thread::sleep_for(std::chrono::milliseconds(60));

  const auto stats = session.stats();
  CHECK_EQ(stats.error_count, std::uint64_t{1});      // terminal unique
  CHECK_EQ(stats.sink_fault_count, std::uint64_t{1});
  CHECK_EQ(stats.segment_done_count, std::uint64_t{0});
  CHECK_EQ(stats.queued_segment_count, std::uint64_t{0});  // the queue was dropped
  CHECK(session.state() == SessionState::FAILED);
  CHECK(session.speak(segment("f3", std::string(4, 'c'), true), error) == SpeakResult::Invalid);
  // `tts.ended` must never follow a terminal error (docs/20 §tts.end).
  CHECK_EQ(count_kind(session.drain_events(), SessionEvent::Kind::Ended), std::size_t{0});
  CHECK_EQ(consumer.dropped(), std::uint64_t{0});
}

// TEST-TTS-003/#58 (E3) · the segment-internal revision abort also surfaces `-15`
// from the engine, but with the session alive: it must stay a silent
// GENERATING → GENERATING discard — never a CANCELLED, never an error — and the
// newer snapshot still finalizes exactly once.
TEST(revision_abort_surfaces_minus15_without_cancelling_the_session) {
  GateEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  FrameRing consumer(ring.region, 16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  CHECK(session.speak(segment("live", std::string(20, 'o'), true, 1), error) ==
        SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(engine.wait_calls(1));
  CHECK(session.speak(segment("live", std::string(20, 'n'), true, 2), error) ==
        SpeakResult::Accepted);
  CHECK(session.state() == SessionState::GENERATING);  // never CANCELLED
  engine.release();
  // GateEngine's sink calls now see a dropped fence → upstream `-15` on the old
  // attempt; the newer snapshot must still run and finalize.
  std::vector<SessionEvent> events;
  CHECK(pump(session, consumer, events, [&](const std::vector<SessionEvent>& seen) {
    return count_done(seen, "live", 2) == 1;
  }));
  const auto stats = session.stats();
  CHECK_EQ(stats.error_count, std::uint64_t{0});
  CHECK_EQ(stats.sink_fault_count, std::uint64_t{0});
  CHECK_EQ(stats.cancel_count, std::uint64_t{0});
  CHECK_EQ(count_done(events, "live", 1), std::size_t{0});
  CHECK_EQ(count_audio(events, "live", 1), std::size_t{0});
  CHECK_EQ(stats.segment_done_count, std::uint64_t{1});  // one terminal, no duplicate
  CHECK(session.state() == SessionState::COMPLETE);
}

// #58 (E3) · the pure hold window (`--fault-sink-hold-at-callback`, no error armed)
// pins the in-flight zero-commit state, so the revision-abort `-15` is reproducible
// without a special engine: the old attempt returns -15 purely because its fence is
// gone, and the newer snapshot still runs and owns the only terminal.
TEST(sink_hold_window_pins_inflight_revision_abort) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  engine.armSinkHoldAtCallback(0);
  engine.armSinkFaultHold(-1);  // park until the test releases, then synthesize normally
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  FrameRing consumer(ring.region, 16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  CHECK(session.speak(segment("ab", std::string(40, 'a'), true, 1), error) == SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(engine.waitSinkFaultParked(5000));
  const auto parked = session.stats();
  CHECK_EQ(parked.audio_chunk_count, std::uint64_t{0});  // provably zero commits
  CHECK(session.state() == SessionState::GENERATING);
  const std::uint64_t first_attempt = parked.active_attempt_id;
  CHECK(first_attempt >= 1);

  CHECK(session.speak(segment("ab", std::string(40, 'b'), true, 2), error) == SpeakResult::Accepted);
  const auto replaced = session.stats();
  CHECK_EQ(replaced.revision_replaced_count, std::uint64_t{1});
  CHECK_EQ(replaced.synthesis_abort_attempt_count, std::uint64_t{1});
  CHECK_EQ(replaced.active_attempt_id, std::uint64_t{0});  // old fence dropped
  engine.releaseSinkFault();  // the parked call now returns -15 through the dead fence

  std::vector<SessionEvent> events;
  CHECK(pump(session, consumer, events, [&](const std::vector<SessionEvent>& seen) {
    return count_done(seen, "ab", 2) == 1;
  }));
  CHECK_EQ(count_audio(events, "ab", 1), std::size_t{0});  // aborted attempt committed none
  CHECK_EQ(count_done(events, "ab", 1), std::size_t{0});
  CHECK(count_audio(events, "ab", 2) >= 1);
  CHECK_EQ(count_kind(events, SessionEvent::Kind::Error), std::size_t{0});
  const auto after = session.stats();
  CHECK_EQ(after.error_count, std::uint64_t{0});
  CHECK_EQ(after.sink_fault_count, std::uint64_t{0});  // a fence-dead -15 is never a fault
  CHECK_EQ(after.cancel_count, std::uint64_t{0});      // ... and never a cancellation
  CHECK_EQ(after.segment_done_count, std::uint64_t{1});
  CHECK(after.active_attempt_id >= first_attempt);
  CHECK(session.state() == SessionState::COMPLETE);
}

// TEST-TTS-005 (E3) · cancel is idempotent from every state, records CANCELLED only
// through the frozen GENERATING edge, and blocks re-submission afterwards.
TEST(cancel_is_idempotent_and_rejects_re_submission) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  {  // IDLE: cancel is a session-close operation, no Generation edge invented.
    TtsSession session(&engine);
    std::string error;
    CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
    SharedRing ring = diis::audio::create_shared_ring(4);
    CHECK(session.attach_ring(std::move(ring), 4, 1, error));
    session.cancel();
    session.cancel();
    CHECK(session.state() == SessionState::CLOSED);
    CHECK_EQ(session.stats().cancel_count, std::uint64_t{1});
    CHECK(session.speak(segment("g", std::string(4, 'x'), true), error) == SpeakResult::Invalid);
    CHECK_EQ(session.drain_events().size(), std::size_t{0});
    session.close();
    CHECK(session.state() == SessionState::CLOSED);
  }
  {  // GENERATING: CANCELLED terminal, queue dropped, repeats are no-ops.
    TtsSession session(&engine);
    std::string error;
    CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
    SharedRing ring = diis::audio::create_shared_ring(1);  // writer stalls => in flight
    FrameRing consumer(ring.region, 1);
    CHECK(session.attach_ring(std::move(ring), 1, 1, error));
    CHECK(session.speak(segment("g", std::string(60, 'y'), true), error) == SpeakResult::Accepted);
    CHECK(session.speak(segment("queued", std::string(20, 'q'), true), error) ==
          SpeakResult::Accepted);
    session.start_pending_job();
    CHECK(wait_until([&] { return session.stats().ring_backpressure_count > 0; }));
    CHECK(session.state() == SessionState::GENERATING);
    session.cancel();
    session.cancel();
    session.cancel();
    CHECK(session.state() == SessionState::CANCELLED);
    CHECK_EQ(session.stats().cancel_count, std::uint64_t{1});
    CHECK_EQ(session.stats().queued_segment_count, std::uint64_t{0});
    CHECK(session.speak(segment("later", std::string(4, 'z'), true), error) ==
          SpeakResult::Invalid);
    CHECK(session.end(error) == EndResult::Ok);  // 幂等忽略, no terminator after cancel
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    const auto events = session.drain_events();
    CHECK_EQ(count_kind(events, SessionEvent::Kind::Error), std::size_t{0});
    CHECK_EQ(count_kind(events, SessionEvent::Kind::SegmentDone), std::size_t{0});
    CHECK_EQ(count_kind(events, SessionEvent::Kind::Ended), std::size_t{0});
    CHECK_EQ(session.stats().error_count, std::uint64_t{0});
    session.close();
    CHECK(session.state() == SessionState::CANCELLED);  // close() keeps the terminal
    session.close();
  }
}

// #58 (E3) · close() is an idempotent session-close operation from IDLE, COMPLETE,
// CANCELLED and FAILED, dispatches no event and invents no state-machine edge.
TEST(close_is_idempotent_from_every_non_generating_state) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  std::string error;
  {  // IDLE
    TtsSession session(&engine);
    CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
    SharedRing ring = diis::audio::create_shared_ring(4);
    FrameRing consumer(ring.region, 4);
    CHECK(session.attach_ring(std::move(ring), 4, 1, error));
    session.close();
    session.close();
    CHECK(session.state() == SessionState::CLOSED);
    CHECK_EQ(session.drain_events().size(), std::size_t{0});
    CHECK_EQ(consumer.size(), std::uint64_t{0});
  }
  {  // COMPLETE: the committed terminal survives the close and stays unique.
    TtsSession session(&engine);
    CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
    SharedRing ring = diis::audio::create_shared_ring(16);
    FrameRing consumer(ring.region, 16);
    CHECK(session.attach_ring(std::move(ring), 16, 1, error));
    CHECK(session.speak(segment("c", std::string(20, 'c'), true), error) == SpeakResult::Accepted);
    session.start_pending_job();
    CHECK(wait_until([&] { return session.stats().segment_done_count >= 1; }));
    CHECK(session.state() == SessionState::COMPLETE);
    session.close();
    session.close();
    CHECK(session.state() == SessionState::CLOSED);
    CHECK_EQ(session.stats().error_count, std::uint64_t{0});
    CHECK_EQ(session.stats().segment_done_count, std::uint64_t{1});
  }
  {  // CANCELLED terminal is never rewritten by a close.
    TtsSession session(&engine);
    CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
    SharedRing ring = diis::audio::create_shared_ring(1);
    FrameRing consumer(ring.region, 1);
    CHECK(session.attach_ring(std::move(ring), 1, 1, error));
    CHECK(session.speak(segment("k", std::string(60, 'k'), true), error) == SpeakResult::Accepted);
    session.start_pending_job();
    CHECK(wait_until([&] { return session.stats().ring_backpressure_count > 0; }));
    session.cancel();
    session.close();
    session.close();
    CHECK(session.state() == SessionState::CANCELLED);
    CHECK_EQ(session.stats().error_count, std::uint64_t{0});
    CHECK_EQ(session.drain_events().size(), std::size_t{0});
  }
  {  // FAILED terminal is never rewritten by a close, and stays the only terminal.
    FailingEngine failing(-14, 1);
    TtsSession session(&failing);
    CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
    SharedRing ring = diis::audio::create_shared_ring(8);
    FrameRing consumer(ring.region, 8);
    CHECK(session.attach_ring(std::move(ring), 8, 1, error));
    CHECK(session.speak(segment("f", std::string(20, 'f'), true), error) == SpeakResult::Accepted);
    session.start_pending_job();
    CHECK(wait_until([&] { return session.stats().error_count >= 1; }));
    session.close();
    session.close();
    CHECK(session.state() == SessionState::FAILED);
    CHECK_EQ(session.stats().error_count, std::uint64_t{1});
  }
}

// #58 (E3) · `tts.end` drains the accepted queue, then closes the event stream with
// exactly one `tts.ended` — after the last terminal, with nothing interleaved.
TEST(end_drains_the_queue_then_emits_exactly_one_ended) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(4);
  FrameRing consumer(ring.region, 4);
  CHECK(session.attach_ring(std::move(ring), 4, 1, error));
  CHECK(session.speak(segment("d1", std::string(20, 'a'), true), error) == SpeakResult::Accepted);
  CHECK(session.speak(segment("d2", std::string(20, 'b'), false), error) == SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(session.end(error) == EndResult::Ok);
  CHECK(session.end(error) == EndResult::Ok);  // idempotent
  CHECK_EQ(session.stats().end_count, std::uint64_t{1});
  CHECK(session.speak(segment("d3", std::string(20, 'c'), true), error) == SpeakResult::Invalid);

  std::vector<SessionEvent> events;
  CHECK(pump(session, consumer, events, [&](const std::vector<SessionEvent>& seen) {
    return count_kind(seen, SessionEvent::Kind::Ended) == 1;
  }));
  CHECK_EQ(count_done(events, "d1", 1), std::size_t{1});
  CHECK_EQ(count_done(events, "d2", 1), std::size_t{0});   // final=false never finalizes
  CHECK(count_audio(events, "d2", 1) >= 1);                // ... but its audio streamed
  CHECK_EQ(count_kind(events, SessionEvent::Kind::Error), std::size_t{0});
  CHECK_EQ(count_kind(events, SessionEvent::Kind::Ended), std::size_t{1});
  // `tts.ended` is the last frame and the stream stays shut afterwards.
  CHECK(events.back().kind == SessionEvent::Kind::Ended);
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  CHECK_EQ(session.drain_events().size(), std::size_t{0});
  CHECK_EQ(session.stats().end_count, std::uint64_t{1});
}

// #58 (E3) · `end()` on a session that already drained closes the stream at once;
// a terminal error suppresses the terminator entirely.
TEST(end_on_drained_session_closes_the_stream_once) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(4);
  FrameRing consumer(ring.region, 4);
  CHECK(session.attach_ring(std::move(ring), 4, 1, error));

  CHECK(session.end(error) == EndResult::Ok);  // IDLE, nothing queued
  auto events = session.drain_events();
  CHECK_EQ(events.size(), std::size_t{1});
  CHECK(!events.empty() && events.front().kind == SessionEvent::Kind::Ended);
  CHECK_EQ(events.front().epoch, std::uint64_t{3});
  CHECK(session.end(error) == EndResult::Ok);
  std::this_thread::sleep_for(std::chrono::milliseconds(40));
  CHECK_EQ(session.drain_events().size(), std::size_t{0});
  CHECK_EQ(session.stats().end_count, std::uint64_t{1});
  CHECK(session.speak(segment("g", std::string(4, 'x'), true), error) == SpeakResult::Invalid);
}

TEST(queued_segments_synthesize_in_arrival_order_without_interleaving) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  FrameRing consumer(ring.region, 16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));

  CHECK(session.speak(segment("q1", std::string(20, 'a'), true), error) == SpeakResult::Accepted);
  CHECK(session.speak(segment("q2", std::string(20, 'b'), true), error) == SpeakResult::Accepted);
  CHECK(session.speak(segment("q3", std::string(20, 'c'), true), error) == SpeakResult::Accepted);
  // Queue depth is not asserted here: the worker may already have dispatched, so
  // only the accept count is deterministic before the wake.
  CHECK_EQ(session.stats().speak_accepted_count, std::uint64_t{3});
  session.start_pending_job();

  std::vector<SessionEvent> events;
  CHECK(pump(session, consumer, events,
             [&](const std::vector<SessionEvent>& seen) {
               return count_done(seen, "q3", 1) == 1;
             }));
  // Single worker: each snapshot's blocks stay contiguous and arrivals keep
  // their order (docs/20 §单 worker 串行, TEST-TTS-003 终态唯一).
  std::size_t index = 0;
  for (const char* id : {"q1", "q2", "q3"}) {
    std::size_t audio = 0;
    std::uint64_t expected_chunk = 0;
    while (index < events.size() && events[index].segment_id == id &&
           events[index].kind == SessionEvent::Kind::AudioReady) {
      CHECK_EQ(events[index].chunk_index, expected_chunk++);
      CHECK_EQ(events[index].revision, std::uint64_t{1});
      audio += 1;
      index += 1;
    }
    CHECK(audio >= 1);
    CHECK(index < events.size());
    CHECK(events[index].kind == SessionEvent::Kind::SegmentDone);
    CHECK_EQ(events[index].segment_id, std::string(id));
    index += 1;
  }
  CHECK_EQ(index, events.size());
  const auto stats = session.stats();
  CHECK_EQ(stats.speak_accepted_count, std::uint64_t{3});
  CHECK_EQ(stats.segment_done_count, std::uint64_t{3});
  CHECK_EQ(stats.error_count, std::uint64_t{0});
  CHECK(session.state() == SessionState::COMPLETE);
  CHECK_EQ(consumer.dropped(), std::uint64_t{0});
}

TEST(queued_revision_replacement_zeroes_old_snapshot_commits) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(1);  // writer stalls after one chunk
  FrameRing consumer(ring.region, 1);
  CHECK(session.attach_ring(std::move(ring), 1, 1, error));

  CHECK(session.speak(segment("hold", std::string(20, 'h'), true), error) == SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().ring_backpressure_count > 0; }));
  // "draft" is queued behind the stalled holder, so it cannot have committed.
  CHECK(session.speak(segment("draft", std::string(20, 'o'), true, 1), error) ==
        SpeakResult::Accepted);
  CHECK(session.speak(segment("draft", std::string(20, 'n'), true, 2), error) ==
        SpeakResult::Accepted);
  const auto mid = session.stats();
  CHECK_EQ(mid.revision_replaced_count, std::uint64_t{1});
  CHECK_EQ(mid.synthesis_abort_attempt_count, std::uint64_t{0});
  CHECK_EQ(mid.active_attempt_id, std::uint64_t{1});  // holder fence stays armed

  std::vector<SessionEvent> events;
  CHECK(pump(session, consumer, events, [&](const std::vector<SessionEvent>& seen) {
    return count_done(seen, "draft", 2) == 1;
  }));
  CHECK_EQ(count_audio(events, "draft", 1), std::size_t{0});  // TEST-TTS-003 judgement
  CHECK(count_audio(events, "draft", 2) >= 1);
  CHECK_EQ(count_done(events, "draft", 1), std::size_t{0});
  CHECK_EQ(count_done(events, "draft", 2), std::size_t{1});
  // Queued replacement never preempts: the holder still owns its own terminal.
  CHECK_EQ(count_done(events, "hold", 1), std::size_t{1});
  CHECK(count_audio(events, "hold", 1) >= 2);
  CHECK_EQ(session.stats().error_count, std::uint64_t{0});
}

TEST(in_flight_revision_replacement_aborts_old_attempt_with_zero_commits) {
  GateEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  FrameRing consumer(ring.region, 16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));

  CHECK(session.speak(segment("live", std::string(20, 'o'), true, 1), error) ==
        SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(engine.wait_calls(1));  // attempt 1 is inside the engine, nothing committed
  const std::uint64_t first_attempt = session.stats().active_attempt_id;
  CHECK(first_attempt >= 1);

  CHECK(session.speak(segment("live", std::string(20, 'n'), true, 2), error) ==
        SpeakResult::Accepted);
  const auto mid = session.stats();
  CHECK_EQ(mid.revision_replaced_count, std::uint64_t{1});
  CHECK_EQ(mid.synthesis_abort_attempt_count, std::uint64_t{1});
  CHECK(session.state() == SessionState::GENERATING);  // GENERATING -> GENERATING
  engine.release();

  std::vector<SessionEvent> events;
  CHECK(pump(session, consumer, events, [&](const std::vector<SessionEvent>& seen) {
    return count_done(seen, "live", 2) == 1;
  }));
  CHECK_EQ(count_audio(events, "live", 1), std::size_t{0});
  CHECK_EQ(count_done(events, "live", 1), std::size_t{0});
  CHECK_EQ(count_done(events, "live", 2), std::size_t{1});
  const auto stats = session.stats();
  CHECK(stats.active_attempt_id > first_attempt);  // attempt_id stays monotonic
  CHECK(stats.stale_or_discarded_chunk_count >= 1);
  CHECK_EQ(stats.error_count, std::uint64_t{0});
  CHECK_EQ(stats.segment_done_count, std::uint64_t{1});
}

TEST(revision_window_rejects_same_backwards_and_after_audio) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(1);
  FrameRing consumer(ring.region, 1);
  CHECK(session.attach_ring(std::move(ring), 1, 1, error));

  CHECK(session.speak(segment("hold", std::string(20, 'h'), true, 1), error) ==
        SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().audio_chunk_count >= 1; }));
  CHECK(session.speak(segment("draft", std::string(20, 'a'), true, 5), error) ==
        SpeakResult::Accepted);
  // Same number and regression are parameter errors (docs/20 §revision 校验).
  CHECK(session.speak(segment("draft", std::string(20, 'b'), true, 5), error) ==
        SpeakResult::Invalid);
  CHECK(session.speak(segment("draft", std::string(20, 'c'), true, 4), error) ==
        SpeakResult::Invalid);
  // The holder committed audio at revision 1, so its window is closed for good.
  CHECK(session.speak(segment("hold", std::string(20, 'z'), true, 2), error) ==
        SpeakResult::Invalid);
  CHECK(!error.empty());
  CHECK(session.state() == SessionState::GENERATING);
  CHECK_EQ(session.stats().error_count, std::uint64_t{0});

  std::vector<SessionEvent> events;
  CHECK(pump(session, consumer, events, [&](const std::vector<SessionEvent>& seen) {
    return count_done(seen, "draft", 5) == 1 && count_done(seen, "hold", 1) == 1;
  }));
  // Rejected snapshots produced nothing; the accepted revisions still finished.
  CHECK_EQ(count_audio(events, "hold", 2), std::size_t{0});
  CHECK_EQ(count_done(events, "hold", 2), std::size_t{0});
  CHECK_EQ(count_done(events, "hold", 1), std::size_t{1});
  // A finished segment never takes another snapshot either.
  CHECK(session.speak(segment("hold", std::string(20, 'q'), true, 3), error) ==
        SpeakResult::Invalid);
  // A brand-new segment still works: the session never broke.
  CHECK(session.speak(segment("after", std::string(20, 'n'), true, 1), error) ==
        SpeakResult::Accepted);
  session.start_pending_job();  // mirrors the tts.speak_accepted -> wake order
  CHECK(pump(session, consumer, events, [&](const std::vector<SessionEvent>& seen) {
    return count_done(seen, "after", 1) == 1;
  }));
  CHECK_EQ(session.stats().error_count, std::uint64_t{0});
}

// Engine that returns success without ever calling the sink: a snapshot can then
// finish with zero committed audio, which keeps its revision window open.
class SilentEngine final : public ITtsEngine {
 public:
  bool init(const TtsEngineConfig&) override { return true; }
  int synthesize(const std::string&, int, int, TtsPcmSink, void*,
                 diis::tts::TtsSynthStats*) override {
    return 0;
  }
  EngineStats stats() const override { return {}; }
  std::string name() const override { return "silent"; }
};

TEST(replacement_of_a_finished_zero_audio_attempt_requeues_the_snapshot) {
  SilentEngine silent;
  FakeTtsEngine fake;
  CHECK(silent.init(TtsEngineConfig{}));
  CHECK(fake.init(TtsEngineConfig{}));
  TtsSession session(&silent);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  FrameRing consumer(ring.region, 16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));

  CHECK(session.speak(segment("quiet", std::string(20, 'q'), false, 1), error) ==
        SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().queued_segment_count == 0; }));
  // No audio committed and no terminal: the window is still open (docs/05).
  CHECK(session.speak(segment("quiet", std::string(20, 'r'), true, 2), error) ==
        SpeakResult::Accepted);
  CHECK_EQ(session.stats().revision_replaced_count, std::uint64_t{1});
  // The replacement must be requeued and actually run to its own terminal.
  // Asserting the transient queue depth here raced the worker: if it was still
  // finishing the previous attempt it popped the snapshot immediately, if it was
  // already waiting it stayed queued (DEC-P6-001 scheduling race). Mirror the
  // service's wake order (`tts.speak_accepted` -> start_pending_job) and assert
  // the stable terminal that proves the snapshot was requeued rather than lost.
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().segment_done_count >= 1; }));
  const auto replaced = session.stats();
  CHECK_EQ(replaced.segment_done_count, std::uint64_t{1});
  CHECK_EQ(replaced.queued_segment_count, std::uint64_t{0});
  CHECK_EQ(replaced.audio_chunk_count, std::uint64_t{0});  // SilentEngine commits none
  CHECK_EQ(replaced.error_count, std::uint64_t{0});
  CHECK(session.state() == SessionState::COMPLETE);
  const auto replaced_events = session.drain_events();
  CHECK_EQ(count_done(replaced_events, "quiet", 2), std::size_t{1});
  CHECK_EQ(count_done(replaced_events, "quiet", 1), std::size_t{0});
  CHECK_EQ(count_audio(replaced_events, "quiet", 1), std::size_t{0});
  CHECK_EQ(consumer.dropped(), std::uint64_t{0});

  // Swap in an engine that actually synthesizes, so the replacement must run.
  TtsSession running(&fake);
  std::string run_error;
  CHECK(running.open(open_params(), run_error) == diis::tts::OpenResult::Ok);
  SharedRing second = diis::audio::create_shared_ring(16);
  FrameRing second_consumer(second.region, 16);
  CHECK(running.attach_ring(std::move(second), 16, 1, run_error));
  CHECK(running.speak(segment("a", std::string(20, 'a'), false, 1), run_error) ==
        SpeakResult::Accepted);
  running.start_pending_job();
  CHECK(wait_until([&] { return running.stats().segment_done_count == 0 &&
                            running.stats().audio_chunk_count >= 1; }));
  std::vector<SessionEvent> events;
  CHECK(pump(running, second_consumer, events, [&](const std::vector<SessionEvent>&) {
    return running.stats().queued_segment_count == 0;
  }));
  // final=false committed audio: the window is closed for good.
  CHECK(running.speak(segment("a", std::string(20, 'b'), true, 2), run_error) ==
        SpeakResult::Invalid);
  CHECK_EQ(running.stats().error_count, std::uint64_t{0});
}

TEST(latest_revision_final_flag_decides_the_terminal) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(1);  // holder stalls the writer
  FrameRing consumer(ring.region, 1);
  CHECK(session.attach_ring(std::move(ring), 1, 1, error));
  CHECK(session.speak(segment("hold", std::string(20, 'h'), true), error) == SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().ring_backpressure_count > 0; }));

  // revision 2 demotes the queued snapshot to final=false: only the latest
  // accepted revision decides whether a terminal is emitted at all (docs/20).
  CHECK(session.speak(segment("flip", std::string(20, 'a'), true, 1), error) == SpeakResult::Accepted);
  CHECK(session.speak(segment("flip", std::string(20, 'b'), false, 2), error) == SpeakResult::Accepted);
  CHECK(session.speak(segment("tail", std::string(20, 'c'), true, 1), error) == SpeakResult::Accepted);

  std::vector<SessionEvent> events;
  CHECK(pump(session, consumer, events, [&](const std::vector<SessionEvent>& seen) {
    return count_done(seen, "tail", 1) == 1;
  }));
  CHECK_EQ(count_done(events, "flip", 1), std::size_t{0});
  CHECK_EQ(count_done(events, "flip", 2), std::size_t{0});
  CHECK(count_audio(events, "flip", 2) >= 1);  // its audio still streams
  CHECK_EQ(count_audio(events, "flip", 1), std::size_t{0});
  CHECK_EQ(count_done(events, "tail", 1), std::size_t{1});
  CHECK_EQ(count_done(events, "hold", 1), std::size_t{1});
  CHECK_EQ(session.stats().error_count, std::uint64_t{0});
  CHECK(session.state() == SessionState::COMPLETE);
}

TEST(attempt_id_must_increase_per_session) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(1);  // holder stalls the writer
  FrameRing consumer(ring.region, 1);
  CHECK(session.attach_ring(std::move(ring), 1, 1, error));

  SegmentRequest holder = segment("hold", std::string(20, 'h'), true, 1);
  holder.attempt_id = 7;
  CHECK(session.speak(holder, error) == SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().audio_chunk_count >= 1; }));
  CHECK_EQ(session.stats().active_attempt_id, std::uint64_t{7});

  SegmentRequest same = segment("draft", std::string(20, 'a'), true, 1);
  same.attempt_id = 7;  // reuse is a parameter error, not a silent requeue
  CHECK(session.speak(same, error) == SpeakResult::Invalid);
  SegmentRequest back = segment("draft", std::string(20, 'b'), true, 1);
  back.attempt_id = 3;
  CHECK(session.speak(back, error) == SpeakResult::Invalid);
  SegmentRequest up = segment("draft", std::string(20, 'c'), true, 1);
  up.attempt_id = 9;
  CHECK(session.speak(up, error) == SpeakResult::Accepted);
  CHECK_EQ(session.stats().queued_segment_count, std::uint64_t{1});

  // Absent attempt_id keeps allocating past the highest seen id.
  CHECK(session.speak(segment("draft2", std::string(20, 'd'), true, 1), error) ==
        SpeakResult::Accepted);
  std::vector<SessionEvent> events;
  CHECK(pump(session, consumer, events, [&](const std::vector<SessionEvent>& seen) {
    return count_done(seen, "draft2", 1) == 1;
  }));
  CHECK(session.stats().active_attempt_id > 9);
  CHECK_EQ(session.stats().error_count, std::uint64_t{0});
}

TEST(end_closes_submit_window_and_is_idempotent) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  FrameRing consumer(ring.region, 16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));

  CHECK(session.speak(segment("before", std::string(20, 'b'), true), error) ==
        SpeakResult::Accepted);
  session.start_pending_job();  // Mirror the worker wake after tts.speak_accepted.
  CHECK(session.end(error) == EndResult::Ok);
  CHECK(session.end(error) == EndResult::Ok);  // idempotent
  CHECK_EQ(session.stats().end_count, std::uint64_t{1});
  CHECK(session.speak(segment("late", std::string(20, 'x'), true), error) == SpeakResult::Invalid);
  CHECK(error.find("submit window") != std::string::npos);
  CHECK(session.speak(segment("late2", std::string(20, 'y'), true), error) == SpeakResult::Invalid);

  // The already-accepted snapshot still streams and finalizes after end().
  std::vector<SessionEvent> events;
  CHECK(pump(session, consumer, events, [&](const std::vector<SessionEvent>& seen) {
    return count_done(seen, "before", 1) == 1;
  }));
  CHECK_EQ(count_audio(events, "late", 1), std::size_t{0});
  CHECK_EQ(session.stats().error_count, std::uint64_t{0});

  session.close();  // close() in a non-GENERATING state stays idempotent
  session.close();
  CHECK(session.state() == SessionState::CLOSED);
  CHECK(session.speak(segment("closed", std::string(20, 'z'), true), error) == SpeakResult::Invalid);
}

TEST(open_enforces_the_three_voice_whitelist) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  for (const char* voice : {"ltvox-01", "ltvox-02", "ltvox-03"}) {
    TtsSession session(&engine);
    std::string error;
    OpenParams params = open_params();
    params.voice_id = voice;
    CHECK(session.open(params, error) == diis::tts::OpenResult::Ok);
  }
  for (const char* voice : {"ltvox-04", "v", "", "LTVOX-01"}) {
    TtsSession session(&engine);
    std::string error;
    OpenParams params = open_params();
    params.voice_id = voice;
    CHECK(session.open(params, error) == diis::tts::OpenResult::Unsupported);
    CHECK(!error.empty());
  }
  CHECK(diis::tts::voice_supported("ltvox-02"));
  CHECK(!diis::tts::voice_supported("ltvox-09"));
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

// CODING_STANDARDS §4 regression (review §4.1 C++): a parked CI-engine fault that
// the test never released must NOT wedge `~TtsSession`/`close()` on join. Before the
// `ITtsEngine::on_session_terminating()` hook this hung the whole ctest process to
// timeout; now close() releases the park itself, so teardown always completes.
TEST(parked_sink_fault_close_joins_without_explicit_release) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  engine.armSinkHoldAtCallback(0);  // park on the very first callback
  engine.armSinkFaultHold(-1);      // park until released (never released below)
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  CHECK(session.speak(segment("park", std::string(40, 'p'), true), error) == SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(engine.waitSinkFaultParked(5000));  // worker is parked inside synthesize
  // Do NOT call engine.releaseSinkFault(): close() must self-release so the join
  // returns. Bounding the call is the regression oracle — a hang never reaches it.
  const auto t0 = std::chrono::steady_clock::now();
  session.close();
  CHECK(elapsed_ms(t0) < 3000);              // joined promptly, not at timeout
  CHECK(session.state() == SessionState::CLOSED);
}

// DEC-P6-001 regression (park/join hang): a release signal that lands before the
// worker reaches the park point must not be lost. Before the latch became sticky,
// `parkAtSinkFault()` reset `fault_released_` to false on entry, so this ordering
// parked the worker forever even though the caller had already released it.
TEST(release_before_park_is_not_lost) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  engine.armSinkHoldAtCallback(0);
  engine.armSinkFaultHold(-1);
  engine.releaseSinkFault();  // arrives before synthesize reaches the park point
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  FrameRing consumer(ring.region, 16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  CHECK(session.speak(segment("early", std::string(12, 'e'), true), error) ==
        SpeakResult::Accepted);
  const auto t0 = std::chrono::steady_clock::now();
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().segment_done_count >= 1; }, 3000));
  CHECK(elapsed_ms(t0) < 3000);
  CHECK(session.state() == SessionState::COMPLETE);
  CHECK_EQ(consumer.dropped(), std::uint64_t{0});
  session.close();
  CHECK(session.state() == SessionState::CLOSED);
}

// DEC-P6-001 regression (close/join wakeup): close() must wake the synthesis
// worker and the watchdog through the mutex that guards their predicates. A
// notification landing between predicate evaluation and waiting used to be lost,
// wedging the join with zero CPU; repeated teardown keeps that window exercised.
TEST(close_joins_promptly_across_repeated_teardowns) {
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < 200; ++i) {
    FakeTtsEngine engine;
    CHECK(engine.init(TtsEngineConfig{}));
    TtsSession session(&engine);
    std::string error;
    CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
    SharedRing ring = diis::audio::create_shared_ring(8);
    CHECK(session.attach_ring(std::move(ring), 8, 1, error));
    if (i % 2 == 0) {
      CHECK(session.speak(segment("t", std::string(400, 't'), true), error) ==
            SpeakResult::Accepted);
      session.start_pending_job();
    }
    session.close();
    CHECK(session.state() == SessionState::CLOSED);
  }
  CHECK(elapsed_ms(t0) < 5000);
}

// docs/20 §诊断指标 (review P1-3): the service now carries a server-side
// `ignored_message_count` in `SessionStats`. It defaults to zero and is bumped only
// by record_ignored_message() (the wire path counts unparseable/unknown frames);
// ordinary semantic rejects such as a bad revision do NOT touch it.
TEST(stats_report_ignored_message_count) {
  FakeTtsEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  CHECK_EQ(session.stats().ignored_message_count, std::uint64_t{0});
  session.record_ignored_message();
  session.record_ignored_message();
  CHECK_EQ(session.stats().ignored_message_count, std::uint64_t{2});
  // A semantic reject on a well-formed request is not an ignored message.
  CHECK(session.speak(segment("bad", std::string(4, 'b'), true, 0), error) == SpeakResult::Invalid);
  CHECK_EQ(session.stats().ignored_message_count, std::uint64_t{2});
}

// The complete upstream negative-code table (docs/20 §上游返回码映射表, issue-55
// §其他错误映射; issue #59). Every code of the -1..-15 range is listed; unassigned
// codes fall back to the service-side default `UNAVAILABLE` with `retryable:false`
// and never invent a new ErrorCode. `-15` carries the non-cancel branch only —
// the cancel and revision-abort branches are terminal-free (covered by the #58
// `-15` triage tests above).
struct CodeRow {
  int rc;
  const char* code;
  bool retryable;
};

constexpr CodeRow kNegativeCodeTable[] = {
    {-1, "INVALID_ARGUMENT", false}, {-2, "INVALID_ARGUMENT", false},
    {-3, "UNAVAILABLE", false},      {-4, "INVALID_ARGUMENT", false},
    {-5, "INVALID_ARGUMENT", false}, {-6, "UNAVAILABLE", false},
    {-7, "UNAVAILABLE", false},      {-8, "INVALID_ARGUMENT", false},
    {-9, "UNAVAILABLE", false},      {-10, "UNAVAILABLE", false},
    {-11, "UNAVAILABLE", false},     {-12, "UNAVAILABLE", false},
    {-13, "UNAVAILABLE", false},     {-14, "UNAVAILABLE", false},
    {-15, "UNAVAILABLE", true},      {-16, "UNAVAILABLE", false},
};

TEST(error_code_mapping_table) {
  for (const auto& row : kNegativeCodeTable) {
    const diis::tts::EngineError mapped = diis::tts::map_engine_error(row.rc);
    CHECK(std::strcmp(mapped.code, row.code) == 0);
    CHECK(mapped.retryable == row.retryable);
  }
}

// Issue #59: the same table proven through the runtime event stream, per code —
// the session shows exactly one terminal `error`, the mapped `ErrorCode`, the
// mapped `retryable`, and the raw upstream negative code recorded in the message
// description (never the segment text), then refuses re-submission from FAILED.
TEST(runtime_negative_code_mapping_per_code) {
  for (const auto& row : kNegativeCodeTable) {
    FailingEngine engine(row.rc, 1);  // one 200-sample callback: no committed chunk
    CHECK(engine.init(TtsEngineConfig{}));
    TtsSession session(&engine);
    std::string error;
    CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
    SharedRing ring = diis::audio::create_shared_ring(8);
    CHECK(session.attach_ring(std::move(ring), 8, 1, error));
    const std::string text = "码值-" + std::to_string(-row.rc) + "句子";
    CHECK(session.speak(segment("rt", text, true), error) == SpeakResult::Accepted);
    session.start_pending_job();
    CHECK(wait_until([&] { return session.stats().error_count >= 1; }));
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    const auto stats = session.stats();
    CHECK_EQ(stats.error_count, std::uint64_t{1});
    CHECK_EQ(stats.segment_done_count, std::uint64_t{0});
    auto events = session.drain_events();
    std::size_t terminals = 0;
    bool saw_expected_error = false;
    for (const auto& event : events) {
      if (event.kind == SessionEvent::Kind::Error ||
          event.kind == SessionEvent::Kind::SegmentDone)
        terminals += 1;
      if (event.kind != SessionEvent::Kind::Error) continue;
      saw_expected_error = event.error_code == row.code && event.retryable == row.retryable &&
                           event.error_message.find(std::to_string(row.rc)) != std::string::npos &&
                           event.error_message.find(text) == std::string::npos;
    }
    CHECK_EQ(terminals, std::size_t{1});
    CHECK(saw_expected_error);
    CHECK(session.state() == SessionState::FAILED);
    CHECK(session.speak(segment("late", std::string(3, 'x'), true), error) ==
          SpeakResult::Invalid);
  }
}

// FakeTtsEngine with no callbacks: the pure first-chunk window case (the engine
// never emits PCM inside the call).
TEST(first_chunk_watchdog_timeout_is_single_failed_terminal) {
  FakeTtsEngine engine;
  TtsEngineConfig config;
  config.fault_first_chunk_delay_ms = 3500;  // > docs/05 首包 3 s
  CHECK(engine.init(config));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  const auto started = std::chrono::steady_clock::now();
  CHECK(session.speak(segment("wd1", std::string(20, 'd'), true), error) ==
        SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().error_count >= 1; }, 6000));
  const std::int64_t fired_ms = elapsed_ms(started);
  // The terminal lands on the frozen 3 s window, before the 3.5 s stall ends:
  // the watchdog does not merely notice the failure when the engine returns.
  CHECK(fired_ms >= 2900 && fired_ms <= 3450);
  std::this_thread::sleep_for(std::chrono::milliseconds(900));  // stall over: late callbacks
  const auto stats = session.stats();
  CHECK_EQ(stats.error_count, std::uint64_t{1});               // unique terminal
  CHECK_EQ(stats.first_chunk_timeout_count, std::uint64_t{1});
  CHECK_EQ(stats.inter_chunk_timeout_count, std::uint64_t{0});
  CHECK_EQ(stats.audio_chunk_count, std::uint64_t{0});
  CHECK_EQ(stats.segment_done_count, std::uint64_t{0});
  CHECK_EQ(stats.sink_fault_count, std::uint64_t{0});  // the timed-out -15 is not a sink fault
  CHECK_EQ(stats.queued_segment_count, std::uint64_t{0});
  const auto events = session.drain_events();
  CHECK_EQ(count_kind(events, SessionEvent::Kind::Error), std::size_t{1});
  CHECK_EQ(count_kind(events, SessionEvent::Kind::AudioReady), std::size_t{0});
  CHECK_EQ(count_kind(events, SessionEvent::Kind::SegmentDone), std::size_t{0});
  bool timeout_shape = false;
  for (const auto& event : events) {
    if (event.kind != SessionEvent::Kind::Error) continue;
    timeout_shape = event.error_code == "TIMEOUT" && event.retryable &&
                    event.segment_id == "wd1" && event.epoch == open_params().epoch;
  }
  CHECK(timeout_shape);
  CHECK(session.state() == SessionState::FAILED);
  CHECK(session.speak(segment("late", std::string(4, 'l'), true), error) == SpeakResult::Invalid);
}

// docs/20 §块间超时 is measured between Sink callback returns: callbacks that
// keep arriving (every 400 ms < 2 s here) must reset the single watchdog even
// though the whole call outlives the raw 2 s window several times over.
TEST(inter_chunk_watchdog_stays_reset_while_callbacks_keep_arriving) {
  FakeTtsEngine engine;
  TtsEngineConfig config;
  config.fault_inter_chunk_delay_ms = 400;  // every gap < docs/05 块间 2 s
  CHECK(engine.init(config));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(64);
  CHECK(session.attach_ring(std::move(ring), 64, 1, error));
  const auto started = std::chrono::steady_clock::now();
  CHECK(session.speak(segment("wd2", std::string(8, 'c'), true), error) ==
        SpeakResult::Accepted);  // 1280 samples = 7 callbacks ≈ 2.8 s
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().segment_done_count >= 1; }, 9000));
  const std::int64_t done_ms = elapsed_ms(started);
  CHECK(done_ms >= 2200);  // beyond the raw inter-chunk window: resets did the work
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  const auto stats = session.stats();
  CHECK_EQ(stats.error_count, std::uint64_t{0});
  CHECK_EQ(stats.first_chunk_timeout_count, std::uint64_t{0});
  CHECK_EQ(stats.inter_chunk_timeout_count, std::uint64_t{0});
  CHECK_EQ(stats.segment_done_count, std::uint64_t{1});
  CHECK(session.state() == SessionState::COMPLETE);
}

// Engine that streams one committed chunk and then stalls **after the last
// callback returned**, before the call would return. docs/20: the tail-block
// wait is covered by the very same inter-chunk watchdog (no separate branch),
// and a timeout there must discard the eventual normal completion silently.
class TailStallEngine final : public ITtsEngine {
 public:
  bool init(const TtsEngineConfig&) override { return true; }
  int synthesize(const std::string&, int, int, TtsPcmSink sink, void* user,
                 diis::tts::TtsSynthStats*) override {
    std::int16_t block[kEngineCallbackSamples] = {};
    for (int i = 0; i < 5; ++i) {  // 5 x 200 = one committed 960-sample chunk
      if (sink(user, block, kEngineCallbackSamples) != 0) return -15;
    }
    last_return_.store(std::chrono::steady_clock::now(), std::memory_order_release);
    std::this_thread::sleep_for(std::chrono::milliseconds(2500));  // tail stall > 2 s
    returned_.store(true, std::memory_order_release);  // the call is back only now
    return 0;
  }
  diis::tts::EngineStats stats() const override { return {}; }
  std::string last_error() const override { return "tail-stall"; }
  std::string name() const override { return "tail"; }
  bool returned() const { return returned_.load(std::memory_order_acquire); }
  std::chrono::steady_clock::time_point last_return() const {
    return last_return_.load(std::memory_order_acquire);
  }

 private:
  std::atomic<bool> returned_{false};
  std::atomic<std::chrono::steady_clock::time_point> last_return_{};
};

TEST(tail_block_wait_is_covered_by_the_same_watchdog) {
  TailStallEngine engine;
  CHECK(engine.init(TtsEngineConfig{}));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  CHECK(session.speak(segment("wd3", std::string(20, 't'), true), error) ==
        SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().error_count >= 1; }, 6000));
  const std::int64_t since_return =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                            engine.last_return())
          .count();
  CHECK(engine.returned() == false);  // timed out while still inside synthesize
  CHECK(since_return >= 1900 && since_return <= 2400);  // the 2 s inter-chunk window
  std::this_thread::sleep_for(std::chrono::milliseconds(600));  // the call returns rc=0
  const auto stats = session.stats();
  CHECK_EQ(stats.error_count, std::uint64_t{1});
  CHECK_EQ(stats.inter_chunk_timeout_count, std::uint64_t{1});
  CHECK_EQ(stats.first_chunk_timeout_count, std::uint64_t{0});
  CHECK_EQ(stats.segment_done_count, std::uint64_t{0});  // no late segment_done
  CHECK_EQ(stats.audio_chunk_count, std::uint64_t{1});   // frozen at the pre-timeout commits
  const auto events = session.drain_events();
  CHECK_EQ(count_kind(events, SessionEvent::Kind::Error), std::size_t{1});
  CHECK_EQ(count_kind(events, SessionEvent::Kind::SegmentDone), std::size_t{0});
  CHECK_EQ(count_kind(events, SessionEvent::Kind::AudioReady), std::size_t{1});
  CHECK(session.state() == SessionState::FAILED);
}

// The watchdog "engine-side abort" is the V3 cancel-path mechanism: drop the
// attempt fence so every later Sink callback refuses (surfacing -15 from the
// engine) and the residual stream is discarded with zero events.
TEST(watchdog_abort_uses_the_fence_like_cancel) {
  FakeTtsEngine engine;
  TtsEngineConfig config;
  config.fault_first_chunk_delay_ms = 3300;
  CHECK(engine.init(config));
  TtsSession session(&engine);
  std::string error;
  CHECK(session.open(open_params(), error) == diis::tts::OpenResult::Ok);
  SharedRing ring = diis::audio::create_shared_ring(16);
  CHECK(session.attach_ring(std::move(ring), 16, 1, error));
  CHECK(session.speak(segment("wd4", std::string(30, 'f'), true), error) ==
        SpeakResult::Accepted);
  session.start_pending_job();
  CHECK(wait_until([&] { return session.stats().error_count >= 1; }, 6000));
  CHECK_EQ(session.stats().active_attempt_id, std::uint64_t{0});  // fence dropped
  CHECK(wait_until([&] { return session.stats().stale_or_discarded_chunk_count >= 1; }, 5000));
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  const auto stats = session.stats();
  CHECK_EQ(stats.error_count, std::uint64_t{1});  // the late -15 never maps to a second error
  CHECK_EQ(stats.sink_fault_count, std::uint64_t{0});
  CHECK_EQ(stats.audio_chunk_count, std::uint64_t{0});
  CHECK_EQ(stats.segment_done_count, std::uint64_t{0});
}

TEST(voice_number_mapping) {
  CHECK_EQ(diis::tts::voice_number("ltvox-01"), 1);
  CHECK_EQ(diis::tts::voice_number("ltvox-02"), 2);
  CHECK_EQ(diis::tts::voice_number("ltvox-03"), 3);
  CHECK_EQ(diis::tts::voice_number("unknown"), 1);
}

}  // namespace

int main() { return diis::test::run_all(); }
