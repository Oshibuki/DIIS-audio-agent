// P5-V11 (#66): MeloTTS vits-melo-tts-zh_en offline batch synthesizer for the
// docs/21 second-candidate evaluation lane. Standalone, manually built by
// scripts/acceptance/tts-eval-melotts-batch.py (never a CI target); links the
// persistent prebuilt sherpa-onnx 1.13.8 C API (libsherpa-onnx-c-api.so) via
// DT_RPATH, exactly like the P4 selfcheck binaries. Reads ids+texts from a
// TSV, writes one native-sample-rate WAV per line plus a JSONL timing record.
// Not part of any real-time TTS provider path (DEC-P5-006).
#include <sys/stat.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include <sherpa-onnx/c-api/c-api.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"

namespace {

struct Options {
  std::string model_dir;
  std::string text_file;
  std::string out_dir;
  std::string jsonl;
  int32_t num_threads = 1;
  int32_t sid = 0;
  float speed = 1.0f;
};

void usage(const char* argv0) {
  std::fprintf(stderr,
               "usage: %s --model-dir DIR --text-file FILE --out-dir DIR\n"
               "          [--jsonl FILE] [--num-threads N] [--sid N] [--speed F]\n"
               "text file lines: <id> TAB <utf8 text>\n",
               argv0);
}

bool parse(int argc, char** argv, Options* o) {
  for (int i = 1; i < argc; ++i) {
    const std::string k = argv[i];
    auto next = [&](std::string* d) -> bool {
      if (i + 1 >= argc) return false;
      *d = argv[++i];
      return true;
    };
    std::string v;
    if (k == "--model-dir") {
      if (!next(&o->model_dir)) return false;
    } else if (k == "--text-file") {
      if (!next(&o->text_file)) return false;
    } else if (k == "--out-dir") {
      if (!next(&o->out_dir)) return false;
    } else if (k == "--jsonl") {
      if (!next(&o->jsonl)) return false;
    } else if (k == "--num-threads") {
      if (!next(&v)) return false;
      o->num_threads = std::stoi(v);
    } else if (k == "--sid") {
      if (!next(&v)) return false;
      o->sid = std::stoi(v);
    } else if (k == "--speed") {
      if (!next(&v)) return false;
      o->speed = std::stof(v);
    } else {
      usage(argv[0]);
      return false;
    }
  }
  return !o->model_dir.empty() && !o->text_file.empty() && !o->out_dir.empty();
}

}  // namespace

int main(int argc, char** argv) {
  Options opt;
  if (!parse(argc, argv, &opt)) {
    usage(argv[0]);
    return 2;
  }
  ::mkdir(opt.out_dir.c_str(), 0755);

  SherpaOnnxOfflineTtsConfig config;
  std::memset(&config, 0, sizeof(config));
  const std::string model = opt.model_dir + "/model.onnx";
  const std::string lexicon = opt.model_dir + "/lexicon.txt";
  const std::string tokens = opt.model_dir + "/tokens.txt";
  const std::string dict_dir = opt.model_dir + "/dict";
  config.model.vits.model = model.c_str();
  config.model.vits.lexicon = lexicon.c_str();
  config.model.vits.tokens = tokens.c_str();
  config.model.vits.dict_dir = dict_dir.c_str();  // jieba dict for zh_en
  config.model.vits.data_dir = nullptr;           // MIT package needs no espeak-ng
  config.model.vits.noise_scale = 0.667f;
  config.model.vits.noise_scale_w = 0.8f;
  config.model.vits.length_scale = 1.0f;
  config.model.num_threads = opt.num_threads;
  config.model.provider = "cpu";
  config.model.debug = 0;
  config.max_num_sentences = 1;

  const SherpaOnnxOfflineTts* tts = SherpaOnnxCreateOfflineTts(&config);
  if (tts == nullptr) {
    std::fprintf(stderr, "melotts: failed to create OfflineTts from %s\n",
                 opt.model_dir.c_str());
    return 1;
  }
  const int32_t rate = SherpaOnnxOfflineTtsSampleRate(tts);
  const int32_t speakers = SherpaOnnxOfflineTtsNumSpeakers(tts);
  std::printf("melotts: engine ready sample_rate=%d speakers=%d num_threads=%d\n",
              static_cast<int>(rate), static_cast<int>(speakers),
              static_cast<int>(opt.num_threads));
  if (opt.sid >= speakers) {
    std::fprintf(stderr, "melotts: sid %d out of range (speakers=%d)\n",
                 static_cast<int>(opt.sid), static_cast<int>(speakers));
    SherpaOnnxDestroyOfflineTts(tts);
    return 1;
  }

  std::ifstream in(opt.text_file);
  std::ofstream jsonl;
  if (!opt.jsonl.empty()) jsonl.open(opt.jsonl);
  if (!in) {
    std::fprintf(stderr, "melotts: cannot open %s\n", opt.text_file.c_str());
    SherpaOnnxDestroyOfflineTts(tts);
    return 1;
  }

  int failed = 0;
  std::string line;
  while (std::getline(in, line)) {
    const size_t tab = line.find('\t');
    if (tab == std::string::npos) continue;
    const std::string id = line.substr(0, tab);
    const std::string text = line.substr(tab + 1);
    const auto t0 = std::chrono::steady_clock::now();
    const SherpaOnnxGeneratedAudio* audio =
        SherpaOnnxOfflineTtsGenerate(tts, text.c_str(), opt.sid, opt.speed);
    const double ms = std::chrono::duration<double, std::milli>(
                          std::chrono::steady_clock::now() - t0).count();
    if (audio == nullptr || audio->n <= 0) {
      std::printf("{\"id\":\"%s\",\"status\":\"failed\",\"synth_ms\":%.1f}\n",
                  id.c_str(), ms);
      if (jsonl) jsonl << "{\"id\":\"" << id << "\",\"status\":\"failed\",\"synth_ms\":"
                       << ms << "}\n";
      failed += 1;
      continue;
    }
    const int32_t n = audio->n;
    const std::string wav = opt.out_dir + "/" + id + ".wav";
    const int32_t ok = SherpaOnnxWriteWave(audio->samples, n, audio->sample_rate,
                                           wav.c_str());
    SherpaOnnxDestroyOfflineTtsGeneratedAudio(audio);
    if (ok != 1) {
      std::printf("{\"id\":\"%s\",\"status\":\"write_failed\",\"synth_ms\":%.1f}\n",
                  id.c_str(), ms);
      failed += 1;
      continue;
    }
    std::printf(
        "{\"id\":\"%s\",\"status\":\"ok\",\"wav\":\"%s\",\"samples\":%d,"
        "\"sample_rate\":%d,\"synth_ms\":%.1f}\n",
        id.c_str(), wav.c_str(), static_cast<int>(n), static_cast<int>(rate), ms);
    if (jsonl) {
      jsonl << "{\"id\":\"" << id << "\",\"status\":\"ok\",\"wav\":\"" << wav
            << "\",\"samples\":" << n << ",\"sample_rate\":" << rate
            << ",\"synth_ms\":" << ms << "}\n";
    }
  }
  if (jsonl) jsonl.close();
  SherpaOnnxDestroyOfflineTts(tts);
  std::printf("melotts: done failed=%d\n", failed);
  return failed == 0 ? 0 : 1;
}

#pragma GCC diagnostic pop
