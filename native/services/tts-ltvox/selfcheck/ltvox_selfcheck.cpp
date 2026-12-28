// diis-ltvox-selfcheck — manual target-device verification of the pinned
// LtVox upstream bridge (issue #60). Refuses to run without the model blobs;
// on success synthesizes one Chinese sentence per voice (01 male, 02/03
// female) through LtVoxEngine and writes raw 16 kHz mono s16le PCM files.
// Exit code 0 only if every voice produced non-zero PCM.
// Upstream engine: Apache-2.0, ltvox-esp32c3, pinned commit
// 811d669b07eebcf96c9ad2b72fa022823eeef1c5 (read-only reference; weights stay
// on persistent disk, never in DIIS git).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "ltvox_engine.h"
#include "stream8.h"

namespace {

struct SinkFile {
  std::FILE* file = nullptr;
  std::uint64_t samples = 0;
  int failures = 0;
};

int write_sink(void* user, const std::int16_t* pcm, std::size_t samples) {
  auto* sink = static_cast<SinkFile*>(user);
  if (std::fwrite(pcm, sizeof(std::int16_t), samples, sink->file) != samples) {
    sink->failures += 1;
    return 1;  // non-zero aborts ch8_say_utf8 as -15
  }
  sink->samples += samples;
  return 0;
}

void usage(const char* argv0) {
  std::fprintf(stderr,
               "usage: %s --model-dir DIR | (--acoustic F --vocoder F --lexicon F\n"
               "          [--spk-dir DIR | --spk-01 F --spk-02 F --spk-03 F])\n"
               "          [--out-prefix PATH] [--text UTF8] [--style 0..3] [--voice 1|2|3]\n"
               "Model paths must live on persistent storage (never /tmp or /var/tmp);\n"
               "missing or invalid blobs exit non-zero (refuse to start, no fallback).\n",
               argv0);
}

}  // namespace

int main(int argc, char** argv) {
  diis::tts::TtsEngineConfig config;
  std::string out_prefix = "build/ltvox-selfcheck";
  std::string text = "今天的天气非常晴朗，我们一起出去散步吧。";
  int style = 1;
  int only_voice = 0;  // 0 = all three
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    const bool next = i + 1 < argc;
    auto take = [&](std::string& dst) {
      if (!next) {
        std::fprintf(stderr, "missing value for %s\n", arg.c_str());
        std::exit(2);
      }
      dst = argv[++i];
    };
    if (arg == "--model-dir") {
      take(config.model_dir);
    } else if (arg == "--acoustic") {
      take(config.acoustic);
    } else if (arg == "--vocoder") {
      take(config.vocoder);
    } else if (arg == "--lexicon") {
      take(config.lexicon);
    } else if (arg == "--spk-dir") {
      take(config.spk_dir);
    } else if (arg == "--spk-01") {
      take(config.spk01);
    } else if (arg == "--spk-02") {
      take(config.spk02);
    } else if (arg == "--spk-03") {
      take(config.spk03);
    } else if (arg == "--out-prefix") {
      take(out_prefix);
    } else if (arg == "--text") {
      take(text);
    } else if (arg == "--style") {
      style = std::atoi(argv[++i]);
    } else if (arg == "--voice") {
      only_voice = std::atoi(argv[++i]);
    } else if (arg == "--help" || arg == "-h") {
      usage(argv[0]);
      return 0;
    } else {
      std::fprintf(stderr, "unknown argument: %s\n", arg.c_str());
      usage(argv[0]);
      return 2;
    }
  }
  if (config.model_dir.empty() && (config.acoustic.empty() || config.vocoder.empty() ||
                                   config.lexicon.empty() || config.spk_dir.empty())) {
    std::fprintf(stderr, "selfcheck: --model-dir (or the full explicit blob set) is required\n");
    usage(argv[0]);
    return 2;
  }

  std::printf("ltvox-selfcheck: upstream Apache-2.0 engine @ pin "
              "811d669b07eebcf96c9ad2b72fa022823eeef1c5 (read-only checkout)\n");
  diis::tts::LtVoxEngine engine;
  config.default_voice = only_voice != 0 ? only_voice : 1;
  config.style = style;
  if (!engine.init(config)) {
    std::fprintf(stderr, "SELF_CHECK=REJECT_INIT reason: %s\n", engine.last_error().c_str());
    return 1;
  }
  std::printf("ch8_voice_bytes=%zu ch8_sample_rate=%d\n", engine.workspace_bytes(),
              ch8_sample_rate());

  const int voices[1] = {only_voice};
  const int count = only_voice != 0 ? 1 : 3;
  int failed = 0;
  for (int i = 0; i < count; ++i) {
    const int voice = only_voice != 0 ? voices[0] : i + 1;
    char path[512];
    std::snprintf(path, sizeof(path), "%s-%02d.raw", out_prefix.c_str(), voice);
    std::FILE* file = std::fopen(path, "wb");
    if (file == nullptr) {
      std::fprintf(stderr, "selfcheck: cannot open %s\n", path);
      return 1;
    }
    SinkFile sink{file, 0, 0};
    diis::tts::TtsSynthStats stats;
    const int rc = engine.synthesize(text, style, voice, &write_sink, &sink, &stats);
    std::fclose(file);
    std::printf(
        "voice=%d style=%d rc=%d sink_calls=%llu samples=%llu bytes=%llu pcm=%s samples_eq=%d\n",
        voice, style, rc, static_cast<unsigned long long>(stats.sink_calls),
        static_cast<unsigned long long>(stats.samples),
        static_cast<unsigned long long>(sink.samples), path,
        stats.samples == sink.samples ? 1 : 0);
    if (rc != 0 || sink.failures != 0 || sink.samples == 0 || stats.samples != sink.samples) {
      std::fprintf(stderr, "selfcheck: voice %d failed: %s\n", voice,
                   engine.last_error().c_str());
      failed += 1;
    }
  }
  if (failed != 0) {
    std::fprintf(stderr, "SELF_CHECK=FAIL (%d voices)\n", failed);
    return 1;
  }
  std::printf("SELF_CHECK=OK voices=%d format=16000/mono/s16le\n", count);
  return 0;
}
