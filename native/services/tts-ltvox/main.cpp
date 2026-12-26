#include <cstdio>
#include <cstdlib>
#include <string>

#include "service.h"

namespace {

void usage(const char* argv0) {
  std::fprintf(stderr,
               "usage: %s --socket PATH [--engine fake|ltvox] [--voice ltvox-01|ltvox-02|ltvox-03]\n"
               "          [--style 0|1|2|3]\n"
               "Model paths (--acoustic/--vocoder/--lexicon/--spk-dir/--spk-01..03) are consumed\n"
               "by the ltvox engine once the real-engine slice lands.\n",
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
