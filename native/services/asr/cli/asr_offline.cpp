// P4-V10 (#52): offline (non-streaming) ASR runner for the second candidate
// (Paraformer-zh int8). Separate binary: it is NOT the streaming service
// contract (diis-asr-service + IAsrEngine), which V7 (#48) froze. A non-streaming
// model has no partial/endpoint semantics, so streaming metrics are reported as
// N/A (non-streaming) and must never be compared head-to-head with streaming.

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include <sherpa-onnx/c-api/c-api.h>

#include "json_lite.h"

namespace {

using diis::ipc::JsonObject;
using diis::ipc::JsonValue;

struct Options {
  std::string manifest;
  std::string model;
  std::string tokens;
  std::string wav_root;
  std::string cv_audio_dir;
  std::string out;
  int num_threads = 2;
};

void usage() {
  std::fprintf(stderr,
               "usage: diis-asr-offline --manifest FILE --model model.int8.onnx --tokens tokens.txt\n"
               "  [--num-threads N] [--wav-root DIR] [--cv-audio-dir DIR] [--out FILE]\n");
}

bool parse_args(int argc, char** argv, Options& o) {
  for (int i = 1; i < argc; ++i) {
    const std::string k = argv[i];
    auto next = [&](std::string* out) -> bool {
      if (i + 1 >= argc) return false;
      *out = argv[++i];
      return true;
    };
    std::string v;
    if (k == "--manifest") {
      if (!next(&o.manifest)) return false;
    } else if (k == "--model") {
      if (!next(&o.model)) return false;
    } else if (k == "--tokens") {
      if (!next(&o.tokens)) return false;
    } else if (k == "--num-threads") {
      if (!next(&v)) return false;
      o.num_threads = std::stoi(v);
    } else if (k == "--wav-root") {
      if (!next(&o.wav_root)) return false;
    } else if (k == "--cv-audio-dir") {
      if (!next(&o.cv_audio_dir)) return false;
    } else if (k == "--out") {
      if (!next(&o.out)) return false;
    } else {
      usage();
      return false;
    }
  }
  if (o.manifest.empty() || o.model.empty() || o.tokens.empty()) {
    usage();
    return false;
  }
  return true;
}

bool load_wav(const std::string& path, std::vector<std::int16_t>& pcm, std::string& err) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    err = "cannot open WAV: " + path;
    return false;
  }
  const std::vector<std::uint8_t> b((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
  if (b.size() < 44 || std::memcmp(b.data(), "RIFF", 4) != 0 ||
      std::memcmp(b.data() + 8, "WAVE", 4) != 0) {
    err = "not RIFF/WAVE: " + path;
    return false;
  }
  auto le16 = [&](std::size_t p) -> std::uint16_t {
    return static_cast<std::uint16_t>(b[p] | (static_cast<std::uint16_t>(b[p + 1]) << 8));
  };
  auto le32 = [&](std::size_t p) -> std::uint32_t {
    return static_cast<std::uint32_t>(b[p]) | (static_cast<std::uint32_t>(b[p + 1]) << 8) |
           (static_cast<std::uint32_t>(b[p + 2]) << 16) |
           (static_cast<std::uint32_t>(b[p + 3]) << 24);
  };
  std::uint16_t format = 0, channels = 0, bits = 0;
  std::uint32_t rate = 0;
  std::size_t data_off = 0, data_len = 0;
  for (std::size_t pos = 12; pos + 8 <= b.size();) {
    const std::string id(reinterpret_cast<const char*>(b.data() + pos), 4);
    const std::uint32_t len = le32(pos + 4);
    const std::size_t body = pos + 8;
    if (body + len > b.size()) break;
    if (id == "fmt ") {
      format = le16(body);
      channels = le16(body + 2);
      rate = le32(body + 4);
      bits = le16(body + 14);
    } else if (id == "data") {
      data_off = body;
      data_len = len;
      break;
    }
    pos = body + len + (len & 1);
  }
  if (format != 1 || channels != 1 || bits != 16 || rate != 16000 || data_len == 0) {
    err = "expected 16 kHz mono s16le WAV: " + path;
    return false;
  }
  pcm.resize(data_len / 2);
  for (std::size_t i = 0; i < pcm.size(); ++i) {
    pcm[i] = static_cast<std::int16_t>(le16(data_off + i * 2));
  }
  return true;
}

bool parse_manifest_items(const std::string& text, std::vector<JsonObject>& items, std::string& err) {
  const auto key = text.find("\"items\"");
  if (key == std::string::npos) {
    err = "manifest missing items";
    return false;
  }
  const auto open_br = text.find('[', key);
  if (open_br == std::string::npos) {
    err = "manifest items is not an array";
    return false;
  }
  std::size_t pos = open_br + 1;
  while (pos < text.size()) {
    const auto c = text[pos];
    if (c == ']') return true;
    if (c == '{') {
      const std::size_t start = pos;
      int depth = 0;
      bool in_str = false;
      for (; pos < text.size(); ++pos) {
        const char ch = text[pos];
        if (in_str) {
          if (ch == '\\') {
            ++pos;
          } else if (ch == '"') {
            in_str = false;
          }
          continue;
        }
        if (ch == '"') in_str = true;
        else if (ch == '{') ++depth;
        else if (ch == '}') {
          --depth;
          if (depth == 0) {
            ++pos;
            break;
          }
        }
      }
      JsonObject item;
      if (!diis::ipc::parse_object(text.substr(start, pos - start), item, err)) {
        err = "manifest item parse failed: " + err;
        return false;
      }
      items.push_back(std::move(item));
      continue;
    }
    ++pos;
  }
  err = "manifest items array unterminated";
  return false;
}

std::string field_string(const JsonObject& o, const char* key) {
  const auto it = o.find(key);
  return it != o.end() && it->second.type == JsonValue::Type::String ? it->second.text : "";
}

std::string resolve_audio_path(const std::string& ref, const std::string& wav_root,
                               const std::string& cv_dir, const std::string& manifest) {
  if (ref.rfind("cv:", 0) == 0 && !cv_dir.empty()) return cv_dir + "/" + ref.substr(3);
  if (!ref.empty() && ref.front() == '/') return ref;
  std::string base = wav_root;
  if (base.empty()) {
    const auto slash = manifest.find_last_of('/');
    base = slash == std::string::npos ? "." : manifest.substr(0, slash);
  }
  return base + "/" + ref;
}

}  // namespace

int main(int argc, char** argv) {
  Options opt;
  if (!parse_args(argc, argv, opt)) return 2;

  SherpaOnnxOfflineRecognizerConfig rc{};
  rc.feat_config.sample_rate = 16000;
  rc.feat_config.feature_dim = 80;
  rc.model_config.paraformer.model = opt.model.c_str();
  rc.model_config.tokens = opt.tokens.c_str();
  rc.model_config.num_threads = opt.num_threads;
  rc.model_config.debug = 0;
  rc.model_config.provider = "cpu";
  rc.model_config.model_type = "paraformer";
  rc.decoding_method = "greedy_search";

  const SherpaOnnxOfflineRecognizer* rec = SherpaOnnxCreateOfflineRecognizer(&rc);
  if (!rec) {
    std::fprintf(stderr, "failed to create offline recognizer: %s\n", opt.model.c_str());
    return 2;
  }

  std::ifstream in(opt.manifest);
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  std::vector<JsonObject> items;
  std::string err;
  if (!in || !parse_manifest_items(text, items, err)) {
    std::fprintf(stderr, "manifest parse failed: %s\n", err.c_str());
    SherpaOnnxDestroyOfflineRecognizer(rec);
    return 2;
  }

  FILE* out = stdout;
  if (!opt.out.empty()) {
    out = std::fopen(opt.out.c_str(), "w");
    if (!out) {
      std::fprintf(stderr, "cannot open out file: %s\n", opt.out.c_str());
      SherpaOnnxDestroyOfflineRecognizer(rec);
      return 2;
    }
  }

  std::size_t ok = 0, blocked = 0;
  for (const auto& item : items) {
    const std::string id = field_string(item, "id");
    if (field_string(item, "status") == "blocked") {
      ++blocked;
      continue;
    }
    const std::string wav =
        resolve_audio_path(field_string(item, "audio_ref"), opt.wav_root, opt.cv_audio_dir, opt.manifest);
    std::vector<std::int16_t> pcm;
    std::string werr;
    if (!load_wav(wav, pcm, werr)) {
      JsonObject j;
      j["id"] = JsonValue::make_string(id);
      j["blocked"] = JsonValue::make_bool(true);
      j["reason"] = JsonValue::make_string(werr);
      std::fprintf(out, "%s\n", diis::ipc::dump_object(j).c_str());
      ++blocked;
      continue;
    }
    std::vector<float> wave(pcm.size());
    for (std::size_t i = 0; i < pcm.size(); ++i) wave[i] = static_cast<float>(pcm[i]) / 32768.0f;

    const auto t0 = std::chrono::steady_clock::now();
    const SherpaOnnxOfflineStream* stream = SherpaOnnxCreateOfflineStream(rec);
    SherpaOnnxAcceptWaveformOffline(stream, 16000, wave.data(), static_cast<int32_t>(wave.size()));
    SherpaOnnxDecodeOfflineStream(rec, stream);
    const SherpaOnnxOfflineRecognizerResult* r = SherpaOnnxGetOfflineStreamResult(stream);
    const std::string hyp = r && r->text ? r->text : "";
    if (r) SherpaOnnxDestroyOfflineRecognizerResult(r);
    SherpaOnnxDestroyOfflineStream(stream);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - t0).count();

    JsonObject j;
    j["id"] = JsonValue::make_string(id);
    j["blocked"] = JsonValue::make_bool(false);
    j["text"] = JsonValue::make_string(hyp);
    j["decode_ms"] = JsonValue::make_number(static_cast<double>(ms));
    j["audio_ms"] = JsonValue::make_number(static_cast<double>(pcm.size() / 16));
    const std::string line = diis::ipc::dump_object(j) + "\n";
    std::fwrite(line.data(), 1, line.size(), out);
    std::fflush(out);
    ++ok;
  }
  if (out != stdout) std::fclose(out);
  SherpaOnnxDestroyOfflineRecognizer(rec);
  std::fprintf(stderr, "OFFLINE_SUMMARY clips=%zu ok=%zu blocked=%zu model=%s\n", items.size(), ok,
               blocked, opt.model.c_str());
  return ok + blocked == items.size() ? 0 : 1;
}
