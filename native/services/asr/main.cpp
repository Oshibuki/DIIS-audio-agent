#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "service.h"

namespace {

void usage(const char* argv0) {
  std::fprintf(stderr,
               "usage: %s --socket PATH [--engine fake] [--partial-interval-samples N]\n"
               "          [--no-final] [--crash-on-first-accept] [--crash-on-finalize]\n"
               "          [--crash-after-accepts N]\n",
               argv0);
}

}  // namespace

int main(int argc, char** argv) {
  diis::asr::ServiceOptions options;
  options.socket_path = "";
  std::string engine = "fake";
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    const bool has_next = i + 1 < argc;
    if (arg == "--socket" && has_next) {
      options.socket_path = argv[++i];
    } else if (arg == "--engine" && has_next) {
      engine = argv[++i];
    } else if (arg == "--partial-interval-samples" && has_next) {
      options.engine.partial_interval_samples = std::atoi(argv[++i]);
    } else if (arg == "--no-final") {
      options.engine.produce_final = false;
    } else if (arg == "--crash-on-first-accept") {
      options.engine.crash_after_accepts = 0;
    } else if (arg == "--crash-on-finalize") {
      options.engine.crash_on_finalize = true;
    } else if (arg == "--crash-after-accepts" && has_next) {
      options.engine.crash_after_accepts = std::atoi(argv[++i]);
    } else if (arg == "--help" || arg == "-h") {
      usage(argv[0]);
      return 0;
    } else {
      std::fprintf(stderr, "diis-asr-service: unknown argument %s\n", arg.c_str());
      usage(argv[0]);
      return 2;
    }
  }
  if (engine != "fake") {
    std::fprintf(stderr,
                 "diis-asr-service: engine '%s' not built (DIIS_BUILD_SHERPA_ASR is OFF; see P4-V6)\n",
                 engine.c_str());
    return 2;
  }
  return diis::asr::run_service(options);
}
