// P4-V6 (#44): standalone sherpa-onnx build & inference self-check.
//
// Not part of diis-asr-service. Its sole purpose is to falsify RK-14 on the
// target device: official 1.13.8 headers must match the prebuilt library, the
// process must resolve exactly one coherent sherpa + ORT combo from a fixed
// directory (DT_RPATH, no LD_LIBRARY_PATH), and the local streaming bilingual
// Zipformer int8 weights must transcribe a short WAV into non-empty text.
//
// Usage:
//   diis-sherpa-selfcheck --model-dir <dir> --wav <16k-mono-s16.wav>
//                         [--num-threads N] [--expect-version 1.13.8]

#include <sherpa-onnx/c-api/c-api.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

struct Options {
  std::string model_dir;
  std::string wav;
  std::string encoder;
  std::string decoder;
  std::string joiner;
  std::string tokens;
  std::string expect_version = "1.13.8";
  int32_t num_threads = 2;  // conservative default per docs/18 (RK-12)
};

void Usage(const char* argv0) {
  std::cerr << "usage: " << argv0
            << " --model-dir <dir> --wav <file> [--num-threads N]"
               " [--expect-version <ver>] [--encoder <path>] [--decoder <path>]"
               " [--joiner <path>] [--tokens <path>]\n";
}

bool ParseArgs(int argc, char** argv, Options* opt) {
  for (int i = 1; i < argc; ++i) {
    const std::string key = argv[i];
    auto next = [&](std::string* out) -> bool {
      if (i + 1 >= argc) return false;
      *out = argv[++i];
      return true;
    };
    if (key == "--model-dir") {
      if (!next(&opt->model_dir)) return false;
    } else if (key == "--wav") {
      if (!next(&opt->wav)) return false;
    } else if (key == "--num-threads") {
      std::string v;
      if (!next(&v)) return false;
      try {
        opt->num_threads = std::stoi(v);
      } catch (...) {
        return false;
      }
    } else if (key == "--expect-version") {
      if (!next(&opt->expect_version)) return false;
    } else if (key == "--encoder") {
      if (!next(&opt->encoder)) return false;
    } else if (key == "--decoder") {
      if (!next(&opt->decoder)) return false;
    } else if (key == "--joiner") {
      if (!next(&opt->joiner)) return false;
    } else if (key == "--tokens") {
      if (!next(&opt->tokens)) return false;
    } else if (key == "--help" || key == "-h") {
      Usage(argv[0]);
      return false;
    } else {
      std::cerr << "FAIL unknown argument: " << key << "\n";
      return false;
    }
  }
  if (opt->model_dir.empty() || opt->wav.empty()) {
    Usage(argv[0]);
    return false;
  }
  return true;
}

uint16_t ReadLe16(const std::vector<uint8_t>& b, size_t pos) {
  return static_cast<uint16_t>(b[pos] | (static_cast<uint16_t>(b[pos + 1]) << 8));
}

uint32_t ReadLe32(const std::vector<uint8_t>& b, size_t pos) {
  return static_cast<uint32_t>(b[pos]) |
         (static_cast<uint32_t>(b[pos + 1]) << 8) |
         (static_cast<uint32_t>(b[pos + 2]) << 16) |
         (static_cast<uint32_t>(b[pos + 3]) << 24);
}

// Minimal RIFF/WAVE PCM reader; only 16 kHz / mono / 16-bit PCM is accepted.
bool LoadWav(const std::string& path, std::vector<float>* samples,
             std::string* error) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    *error = "cannot open WAV: " + path;
    return false;
  }
  const std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
  if (b.size() < 44 || std::memcmp(b.data(), "RIFF", 4) != 0 ||
      std::memcmp(b.data() + 8, "WAVE", 4) != 0) {
    *error = "not a RIFF/WAVE file";
    return false;
  }
  int32_t sample_rate = 0;
  int16_t channels = 0;
  int16_t bits = 0;
  uint16_t format = 0;
  size_t data_off = 0, data_len = 0;
  for (size_t pos = 12; pos + 8 <= b.size();) {
    const std::string chunk(reinterpret_cast<const char*>(b.data() + pos), 4);
    const uint32_t len = ReadLe32(b, pos + 4);
    const size_t body = pos + 8;
    if (body + len > b.size()) break;
    if (chunk == "fmt " && len >= 16) {
      format = ReadLe16(b, body);
      channels = static_cast<int16_t>(ReadLe16(b, body + 2));
      sample_rate = static_cast<int32_t>(ReadLe32(b, body + 4));
      bits = static_cast<int16_t>(ReadLe16(b, body + 14));
    } else if (chunk == "data") {
      data_off = body;
      data_len = len;
      break;
    }
    pos = body + len + (len & 1);  // chunks are word-aligned
  }
  if (format != 1 || channels != 1 || bits != 16 || sample_rate != 16000 ||
      data_len == 0) {
    *error = "expected PCM16LE / 1ch / 16000 Hz WAV, got format=" +
             std::to_string(format) + " channels=" + std::to_string(channels) +
             " bits=" + std::to_string(bits) + " rate=" +
             std::to_string(sample_rate);
    return false;
  }
  const size_t n = data_len / 2;
  samples->resize(n);
  for (size_t i = 0; i < n; ++i) {
    const int16_t s = static_cast<int16_t>(ReadLe16(b, data_off + i * 2));
    (*samples)[i] = static_cast<float>(s) / 32768.0f;
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  Options opt;
  if (!ParseArgs(argc, argv, &opt)) return 1;

  // Phase 1: ABI / version identity reported by the linked library itself.
  const char* sherpa_version = SherpaOnnxGetVersionStr();
  const char* sherpa_sha1 = SherpaOnnxGetGitSha1();
  const char* ort_version = SherpaOnnxGetOnnxruntimeVersionStr();
  std::cout << "SHERPA_VERSION " << (sherpa_version ? sherpa_version : "(null)")
            << "\n";
  std::cout << "SHERPA_GIT_SHA1 " << (sherpa_sha1 ? sherpa_sha1 : "(null)")
            << "\n";
  std::cout << "ORT_VERSION " << (ort_version ? ort_version : "(null)") << "\n";
  if (!sherpa_version || !ort_version) {
    std::cerr << "FAIL library version API returned null (ABI mismatch)\n";
    return 2;
  }
  if (!opt.expect_version.empty() && opt.expect_version != sherpa_version) {
    std::cerr << "FAIL header/library version mismatch: expected "
              << opt.expect_version << " got " << sherpa_version << "\n";
    return 2;
  }

  std::vector<float> samples;
  std::string wav_error;
  if (!LoadWav(opt.wav, &samples, &wav_error)) {
    std::cerr << "FAIL " << wav_error << "\n";
    return 3;
  }
  std::cout << "WAV " << opt.wav << " samples=" << samples.size()
            << " duration_s=" << (samples.size() / 16000.0) << "\n";

  const std::string base = opt.model_dir;
  const std::string encoder =
      opt.encoder.empty() ? base + "/encoder-epoch-99-avg-1.int8.onnx" : opt.encoder;
  const std::string decoder =
      opt.decoder.empty() ? base + "/decoder-epoch-99-avg-1.onnx" : opt.decoder;
  const std::string joiner =
      opt.joiner.empty() ? base + "/joiner-epoch-99-avg-1.int8.onnx" : opt.joiner;
  const std::string tokens = opt.tokens.empty() ? base + "/tokens.txt" : opt.tokens;

  for (const auto& p : {encoder, decoder, joiner, tokens}) {
    if (!SherpaOnnxFileExists(p.c_str())) {
      std::cerr << "FAIL missing model file: " << p << "\n";
      return 4;
    }
  }

  SherpaOnnxOnlineRecognizerConfig config;
  std::memset(&config, 0, sizeof(config));
  config.feat_config.sample_rate = 16000;
  config.feat_config.feature_dim = 80;
  config.model_config.transducer.encoder = encoder.c_str();
  config.model_config.transducer.decoder = decoder.c_str();
  config.model_config.transducer.joiner = joiner.c_str();
  config.model_config.tokens = tokens.c_str();
  config.model_config.provider = "cpu";
  config.model_config.num_threads = opt.num_threads;
  config.decoding_method = "greedy_search";
  config.enable_endpoint = 1;

  const SherpaOnnxOnlineRecognizer* recognizer =
      SherpaOnnxCreateOnlineRecognizer(&config);
  if (!recognizer) {
    std::cerr << "FAIL SherpaOnnxCreateOnlineRecognizer returned null "
                 "(symbol/ABI or model load error)\n";
    return 5;
  }
  const SherpaOnnxOnlineStream* stream = SherpaOnnxCreateOnlineStream(recognizer);
  if (!stream) {
    std::cerr << "FAIL SherpaOnnxCreateOnlineStream returned null\n";
    SherpaOnnxDestroyOnlineRecognizer(recognizer);
    return 5;
  }

  const size_t chunk = 3200;  // 0.2 s @ 16 kHz, matches sherpa examples
  int32_t partial_count = 0;
  int32_t endpoint_count = 0;
  std::string last_text;
  auto decode_ready = [&]() {
    while (SherpaOnnxIsOnlineStreamReady(recognizer, stream)) {
      SherpaOnnxDecodeOnlineStream(recognizer, stream);
      const SherpaOnnxOnlineRecognizerResult* r =
          SherpaOnnxGetOnlineStreamResult(recognizer, stream);
      if (r && r->text && r->text[0] != '\0' && last_text != r->text) {
        last_text = r->text;
        ++partial_count;
        std::cout << "PARTIAL " << last_text << "\n";
      }
      if (r) SherpaOnnxDestroyOnlineRecognizerResult(r);
      if (SherpaOnnxOnlineStreamIsEndpoint(recognizer, stream)) {
        ++endpoint_count;
      }
    }
  };

  for (size_t off = 0; off < samples.size(); off += chunk) {
    const size_t n = std::min(chunk, samples.size() - off);
    SherpaOnnxOnlineStreamAcceptWaveform(stream, 16000, samples.data() + off,
                                         static_cast<int32_t>(n));
    decode_ready();
  }
  SherpaOnnxOnlineStreamInputFinished(stream);
  decode_ready();

  const SherpaOnnxOnlineRecognizerResult* final =
      SherpaOnnxGetOnlineStreamResult(recognizer, stream);
  const std::string final_text = (final && final->text) ? final->text : "";
  if (final) SherpaOnnxDestroyOnlineRecognizerResult(final);
  std::cout << "FINAL " << final_text << "\n";
  std::cout << "STATS partials=" << partial_count
            << " endpoints=" << endpoint_count
            << " nonempty=" << (final_text.empty() ? 0 : 1) << "\n";

  SherpaOnnxDestroyOnlineStream(stream);
  SherpaOnnxDestroyOnlineRecognizer(recognizer);

  if (final_text.empty()) {
    std::cerr << "FAIL empty recognition result on short WAV\n";
    return 6;
  }
  std::cout << "PASS sherpa self-check: single coherent sherpa+ORT ABI and "
               "non-empty streaming transcription\n";
  return 0;
}
