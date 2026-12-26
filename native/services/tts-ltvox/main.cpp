#include <cstdio>
#include <cstdlib>
#include <string>

#include "service.h"

namespace {

void usage(const char* argv0) {
  std::fprintf(stderr,
               "usage: %s --socket PATH [--engine fake|ltvox] [--voice ltvox-01|ltvox-02|ltvox-03]\n"
               "          [--style 0|1|2|3]\n"
               "          [--model-dir DIR | --acoustic F --vocoder F --lexicon F\n"
               "            (--spk-dir DIR | --spk-01 F --spk-02 F --spk-03 F)]  (engine ltvox)\n"
               "The ltvox engine refuses to start on any missing/invalid blob or a /tmp path\n"
               "(docs/20 §资源与配置); no default weight paths are compiled in.\n",
               argv0);
}

}  // namespace

int main(int argc, char** argv) {
  diis::tts::ServiceOptions options;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    const bool has_next = i + 1 < argc;
    if (arg == "--socket" && has_next) {
      options.socket_path = argv[++i];
    } else if (arg == "--engine" && has_next) {
      options.engine_kind = argv[++i];
    } else if (arg == "--voice" && has_next) {
      options.voice_id = argv[++i];
    } else if (arg == "--style" && has_next) {
      options.style = std::atoi(argv[++i]);
    } else if (arg == "--model-dir" && has_next) {
      options.engine.model_dir = argv[++i];
    } else if (arg == "--acoustic" && has_next) {
      options.engine.acoustic = argv[++i];
    } else if (arg == "--vocoder" && has_next) {
      options.engine.vocoder = argv[++i];
    } else if (arg == "--lexicon" && has_next) {
      options.engine.lexicon = argv[++i];
    } else if (arg == "--spk-dir" && has_next) {
      options.engine.spk_dir = argv[++i];
    } else if (arg == "--spk-01" && has_next) {
      options.engine.spk01 = argv[++i];
    } else if (arg == "--spk-02" && has_next) {
      options.engine.spk02 = argv[++i];
    } else if (arg == "--spk-03" && has_next) {
      options.engine.spk03 = argv[++i];
    } else if (arg == "--help" || arg == "-h") {
      usage(argv[0]);
      return 0;
    } else {
      std::fprintf(stderr, "diis-tts-ltvox-service: unknown argument %s\n", arg.c_str());
      usage(argv[0]);
      return 2;
    }
  }
  return diis::tts::run_service(options);
}
