#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace diis::tts {

// The engine seam is fixed at the upstream native shape: ch8_say_utf8 emits
// 16 kHz mono s16le, one sink callback per 200 samples (docs/03 §P1 review,
// docs/20 §引擎接缝). Resampling to other formats happens in the session layer.
constexpr int kEngineNativeSampleRate = 16000;
constexpr std::size_t kEngineCallbackSamples = 200;

// The sink returns 0 to keep synthesizing; a non-zero return aborts the call
// and the engine surfaces the upstream -15 (docs/20 §取消与 -15 区分).
using TtsPcmSink = int (*)(void* user, const std::int16_t* pcm, std::size_t samples);

struct TtsEngineConfig {
  // Provider-level style selection (0 bright / 1 natural / 2 clear / 3 joyful).
  int style = 1;
  // ltvox-01/02/03 map to 1/2/3; the fake engine ignores the value.
  int default_voice = 1;
  // LtVoxEngine blob paths (consumed once the real engine lands, P5-V5+).
  std::string model_dir;
  std::string acoustic;
  std::string vocoder;
  std::string lexicon;
  std::string spk_dir;
  std::string spk01;
  std::string spk02;
  std::string spk03;
  // FakeTtsEngine fault injection (docs/20 §取消与 -15 区分映射, issue #58). Only the
  // CI engine consumes these; `LtVoxEngine` ignores them.
  // - `fault_sink_error_after_chunks >= 0`: after that many Sink callbacks of the
  //   current `synthesize` call the engine surfaces upstream `-15` **without** the
  //   session having cancelled (`--fault-sink-error-after-chunks N`).
  //   `0` means "right after the first published chunk" (5 x 200-sample callbacks).
  // - `fault_sink_hold_at_callback >= 0`: park at that Sink callback for
  //   `fault_sink_hold_ms` milliseconds (`--fault-sink-hold-at-callback N`). With no
  //   error armed this is a pure race window: the attempt is provably inside
  //   `synthesize` (and, at callback 0, has committed nothing) while the control
  //   thread runs.
  // - `fault_sink_hold_ms`: how long that park lasts (`--fault-sink-hold-ms M`); a
  //   negative value parks until an in-process test releases it
  //   (`FakeTtsEngine::release_sink_fault`). Combined with
  //   `fault_sink_error_after_chunks` it decides *which side* of the `-15` a
  //   `cancel()` lands on, so the cancel race is forced rather than timed.
  int fault_sink_error_after_chunks = -1;
  int fault_sink_hold_at_callback = -1;
  int fault_sink_hold_ms = 0;
  // Timeout/crash resilience injection (issue #59, docs/20 §FakeTtsEngine 故障注入
  // 参数; names frozen in docs/20 §引擎接缝):
  // - `fault_first_chunk_delay_ms > 0`: sleep before the **first** Sink callback
  //   (`--fault-first-chunk-delay-ms N`); N > 3000 exercises the frozen first-chunk
  //   watchdog window.
  // - `fault_inter_chunk_delay_ms > 0`: sleep N ms after **every** Sink callback
  //   return — between chunks and also once after the last one before
  //   `synthesize` returns, so `--fault-inter-chunk-delay-ms N` with N > 2000
  //   exercises the inter-chunk window and its tail coverage in one mechanism.
  //   N < 2000 over several callbacks is the "callbacks keep arriving → the
  //   watchdog must NOT fire" timing case.
  // - `crash_after_chunks >= 0`: `std::abort()` right after that many successful
  //   Sink callbacks (`--crash-after-chunks N`; 0 again means "right after the
  //   first published chunk" = 5 callbacks, matching kFirstChunkFaultCallbacks).
  // - `fault_model_invalid`: `synthesize` surfaces the runtime `-14` (invalid
  //   model) without emitting PCM (`--fault-model-invalid`).
  int fault_first_chunk_delay_ms = 0;
  int fault_inter_chunk_delay_ms = 0;
  int crash_after_chunks = -1;
  bool fault_model_invalid = false;
};

struct TtsSynthStats {
  std::uint64_t samples = 0;
  std::uint64_t sink_calls = 0;
};

struct EngineStats {
  std::uint64_t synths = 0;
  std::uint64_t samples = 0;
};

// Injection seam between the TTS session layer and a concrete synthesiser
// (ADR-020, mirrors IAsrEngine). Engines never know epoch, segment identity or
// chunk_index; the session layer stamps those on the control plane.
class ITtsEngine {
 public:
  virtual ~ITtsEngine() = default;
  // Loads and validates every blob; returns false (refusing startup) on a
  // missing file, wrong magic, /tmp path or bad arena (docs/20 §资源与配置).
  virtual bool init(const TtsEngineConfig& config) = 0;
  // Runs one full text snapshot; calls the sink with 16 kHz mono PCM16 blocks
  // of kEngineCallbackSamples. Returns 0 on success or an upstream negative
  // code (-15 on sink abort, -14 invalid model, -1/-2/-4/-5/-8 text errors).
  virtual int synthesize(const std::string& utf8_text, int style, int default_voice,
                         TtsPcmSink sink, void* user, TtsSynthStats* stats_out) = 0;
  virtual EngineStats stats() const = 0;
  virtual std::string last_error() const { return std::string{}; }
  virtual std::string name() const = 0;  // "fake" | "ltvox"
  // Called once from TtsSession::close() immediately before it joins the synthesis
  // worker, so a test-only park inside `synthesize` (the negative
  // `--fault-sink-hold-ms` hold) cannot wedge the join if a CHECK throws before the
  // test releases it. Real engines need no action; the default keeps the seam
  // engine-agnostic (CODING_STANDARDS §4: teardown must not leak the worker).
  virtual void on_session_terminating() noexcept {}
};

// Maps a ltvox voice id to the upstream ch8_voice_select id (1..3). Unknown
// ids keep the session default so the fake engine never dies on labels.
int voice_number(const std::string& voice_id);

// Real LtVox engine factory (P5-V5). Defined in ltvox_engine.cpp, which is
// compiled into diis_tts_core only when DIIS_BUILD_LTVOX_TTS=ON (the same
// gate that defines DIIS_TTS_HAS_LTVOX); callers guard with that macro.
// init() loads and validates every blob and refuses startup on any failure
// (no default weight paths, no fallback to the fake engine).
std::unique_ptr<ITtsEngine> make_ltvox_engine();

}  // namespace diis::tts
