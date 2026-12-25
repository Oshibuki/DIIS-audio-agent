#include <cstdio>
#include <cstdlib>
#include <string>

#include "service.h"

namespace {

void usage(const char* argv0) {
  std::fprintf(stderr,
               "usage: %s --socket PATH [--engine fake|sherpa] [--partial-interval-samples N]\n"
               "          [--model-dir DIR] [--num-threads N] [--disable-endpoint]\n"
               "          [--rule1-trailing-silence S] [--rule2-trailing-silence S]\n"
               "          [--rule3-utterance-length S]\n"
               "          [--no-final] [--crash-on-first-accept] [--crash-on-finalize]\n"
               "          [--crash-after-accepts N]\n",
               argv0);
}

}  // namespace

int main(int argc, char** argv) {
  diis::asr::ServiceOptions options;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    const bool has_next = i + 1 < argc;
    if (arg == "--socket" && has_next) {
      options.socket_path = argv[++i];
    } else if (arg == "--engine" && has_next) {
      options.engine_kind = argv[++i];
    } else if (arg == "--partial-interval-samples" && has_next) {
      options.engine.partial_interval_samples = std::atoi(argv[++i]);
    } else if (arg == "--model-dir" && has_next) {
      options.engine.model_dir = argv[++i];
    } else if (arg == "--num-threads" && has_next) {
      options.engine.num_threads = std::atoi(argv[++i]);
    } else if (arg == "--rule1-trailing-silence" && has_next) {
      options.engine.rule1_trailing_silence_s = std::strtof(argv[++i], nullptr);
    } else if (arg == "--rule2-trailing-silence" && has_next) {
      options.engine.rule2_trailing_silence_s = std::strtof(argv[++i], nullptr);
    } else if (arg == "--rule3-utterance-length" && has_next) {
      options.engine.rule3_utterance_length_s = std::strtof(argv[++i], nullptr);
    } else if (arg == "--disable-endpoint") {
      options.engine.enable_endpoint = false;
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
  return diis::asr::run_service(options);
}
