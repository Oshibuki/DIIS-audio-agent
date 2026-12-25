#include <cstdint>

#include "audio_source.h"
#include "test_framework.h"

using namespace diis::audio;

namespace {

FrameHeader frame_of(std::uint64_t generation) {
  FrameHeader header{};
  header.generation = generation;
  return header;
}

}  // namespace

TEST(source_state_machine_follows_documented_transitions) {
  AudioSource source;
  CHECK(source.state() == SourceState::Closed);

  CHECK(source.open(0));
  CHECK(source.state() == SourceState::Opening);
  CHECK(!source.open(0));  // invalid from Opening

  CHECK(source.opened(10));
  CHECK(source.state() == SourceState::Capturing);
  CHECK_EQ(source.generation(), std::uint64_t{1});

  CHECK(source.device_lost(1'000'000'000));
  CHECK(source.state() == SourceState::Recovering);
  CHECK(!source.device_lost(1'000'000'000));  // invalid from Recovering

  CHECK(source.node_reappeared(2'000'000'000));
  CHECK(source.state() == SourceState::Capturing);
  CHECK_EQ(source.generation(), std::uint64_t{2});
  CHECK_EQ(source.recovery_ns(), std::uint64_t{1'000'000'000});
}

TEST(source_rejects_old_generation_frames) {
  AudioSource source;
  CHECK(source.open(0));
  CHECK(source.opened(0));
  CHECK(source.accept(frame_of(1)));

  CHECK(source.device_lost(1));
  CHECK(!source.accept(frame_of(1)));  // not capturing
  CHECK(source.node_reappeared(2));

  int violations = 0;
  for (int i = 0; i < 100; ++i) {
    if (source.accept(frame_of(1))) ++violations;  // stale generation
  }
  CHECK_EQ(violations, 0);
  CHECK(source.accept(frame_of(2)));
}

TEST(source_recovers_from_ten_cycles_within_five_seconds) {
  AudioSource source;
  CHECK(source.open(0));
  CHECK(source.opened(0));

  std::uint64_t now = 1'000'000'000;
  for (int cycle = 0; cycle < 10; ++cycle) {
    CHECK(source.device_lost(now));
    now += 2'000'000'000;  // absent for 2 s
    CHECK(source.node_reappeared(now));
    CHECK(source.state() == SourceState::Capturing);
    CHECK_EQ(source.generation(), static_cast<std::uint64_t>(cycle + 2));
    CHECK(source.recovery_ns() <= 5'000'000'000);
    CHECK(source.accept(frame_of(source.generation())));
    now += 1'000'000'000;
  }
}

TEST(source_backoff_exhausts_into_failed) {
  ReconnectPolicy policy;
  policy.max_attempts = 3;
  policy.base_backoff_ns = 100'000'000;
  policy.max_backoff_ns = 1'000'000'000;
  AudioSource source(policy);
  CHECK(source.open(0));
  CHECK(source.opened(0));
  CHECK(source.device_lost(0));
  CHECK_EQ(source.next_attempt_ns(), std::uint64_t{100'000'000});

  CHECK(!source.tick(50'000'000));
  CHECK(source.tick(100'000'000));
  CHECK_EQ(source.attempts(), std::uint32_t{1});
  CHECK_EQ(source.next_attempt_ns(), std::uint64_t{300'000'000});
  CHECK(source.tick(300'000'000));
  CHECK_EQ(source.next_attempt_ns(), std::uint64_t{700'000'000});
  CHECK(source.tick(700'000'000));
  CHECK(source.state() == SourceState::Failed);
}

int main() { return diis::test::run_all(); }
