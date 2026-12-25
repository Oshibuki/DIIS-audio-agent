#include "sherpa_engine.h"

#include <cstring>
#include <utility>

namespace diis::asr {
namespace {

bool is_tmp_path(const std::string& path) {
  return path == "/tmp" || path.rfind("/tmp/", 0) == 0;
}

std::string join_path(const std::string& dir, const char* name) {
  if (dir.empty()) return std::string();
  return dir.back() == '/' ? dir + name : dir + "/" + name;
}

}  // namespace

SherpaOnlineEngine::~SherpaOnlineEngine() {
  if (stream_) SherpaOnnxDestroyOnlineStream(stream_);
  if (recognizer_) SherpaOnnxDestroyOnlineRecognizer(recognizer_);
}

bool SherpaOnlineEngine::init(const EngineConfig& config) {
  error_.clear();
  if (config.num_threads < 1 || config.num_threads > 64) {
    error_ = "num_threads must be in [1, 64]";
    return false;
  }
  if (config.rule1_trailing_silence_s <= 0.0f || config.rule2_trailing_silence_s <= 0.0f ||
      config.rule3_utterance_length_s <= 0.0f) {
    error_ = "endpoint rule thresholds must be positive";
    return false;
  }
  encoder_path_ = config.encoder.empty() ? join_path(config.model_dir, "encoder-epoch-99-avg-1.int8.onnx")
                                         : config.encoder;
  decoder_path_ = config.decoder.empty() ? join_path(config.model_dir, "decoder-epoch-99-avg-1.onnx")
                                         : config.decoder;
  joiner_path_ = config.joiner.empty() ? join_path(config.model_dir, "joiner-epoch-99-avg-1.int8.onnx")
                                       : config.joiner;
  tokens_path_ = config.tokens.empty() ? join_path(config.model_dir, "tokens.txt") : config.tokens;

  for (const auto& path : {encoder_path_, decoder_path_, joiner_path_, tokens_path_}) {
    if (path.empty() || is_tmp_path(path)) {
      error_ = "model path is empty or under volatile /tmp: " + path;
      return false;
    }
    if (SherpaOnnxFileExists(path.c_str()) == 0) {
      error_ = "missing model file: " + path;
      return false;
    }
  }

  SherpaOnnxOnlineRecognizerConfig rc;
  std::memset(&rc, 0, sizeof(rc));
  rc.feat_config.sample_rate = 16000;
  rc.feat_config.feature_dim = 80;
  rc.model_config.transducer.encoder = encoder_path_.c_str();
  rc.model_config.transducer.decoder = decoder_path_.c_str();
  rc.model_config.transducer.joiner = joiner_path_.c_str();
  rc.model_config.tokens = tokens_path_.c_str();
  rc.model_config.provider = "cpu";
  rc.model_config.num_threads = config.num_threads;
  rc.decoding_method = "greedy_search";
  rc.enable_endpoint = config.enable_endpoint ? 1 : 0;
  rc.rule1_min_trailing_silence = config.rule1_trailing_silence_s;
  rc.rule2_min_trailing_silence = config.rule2_trailing_silence_s;
  rc.rule3_min_utterance_length = config.rule3_utterance_length_s;

  recognizer_ = SherpaOnnxCreateOnlineRecognizer(&rc);
  if (!recognizer_) {
    error_ = "SherpaOnnxCreateOnlineRecognizer returned null";
    return false;
  }
  if (!recreate_stream()) {
    SherpaOnnxDestroyOnlineRecognizer(recognizer_);
    recognizer_ = nullptr;
    return false;
  }
  config_ = config;
  config_.encoder = encoder_path_;
  config_.decoder = decoder_path_;
  config_.joiner = joiner_path_;
  config_.tokens = tokens_path_;
  return true;
}

bool SherpaOnlineEngine::recreate_stream() {
  if (stream_) {
    SherpaOnnxDestroyOnlineStream(stream_);
    stream_ = nullptr;
  }
  stream_ = SherpaOnnxCreateOnlineStream(recognizer_);
  if (!stream_) {
    error_ = "SherpaOnnxCreateOnlineStream returned null";
    return false;
  }
  last_text_.clear();
  input_finished_ = false;
  segment_final_emitted_ = false;
  return true;
}

std::string SherpaOnlineEngine::result_text() const {
  const SherpaOnnxOnlineRecognizerResult* r =
      SherpaOnnxGetOnlineStreamResult(recognizer_, stream_);
  std::string text;
  if (r) {
    if (r->text) text = r->text;
    SherpaOnnxDestroyOnlineRecognizerResult(r);
  }
  return text;
}

void SherpaOnlineEngine::decode_ready(bool emit_partials) {
  while (SherpaOnnxIsOnlineStreamReady(recognizer_, stream_)) {
    SherpaOnnxDecodeOnlineStream(recognizer_, stream_);
    if (emit_partials) {
      const std::string text = result_text();
      if (!text.empty() && text != last_text_) {
        last_text_ = text;
        pending_.push_back({Hypothesis::Kind::Partial, text});
        ++stats_.partials;
      }
    }
  }
}

void SherpaOnlineEngine::accept(const std::int16_t* pcm, std::size_t samples, bool endpoint_hint) {
  if (!recognizer_ || !stream_) return;

  if (samples > 0 && pcm != nullptr) {
    if (input_finished_) {
      if (!recreate_stream()) return;
    }
    std::vector<float> wave(samples);
    for (std::size_t i = 0; i < samples; ++i) {
      wave[i] = static_cast<float>(pcm[i]) / 32768.0f;
    }
    SherpaOnnxOnlineStreamAcceptWaveform(stream_, 16000, wave.data(), static_cast<int32_t>(samples));
    ++stats_.accepts;
    decode_ready(true);

    if (config_.enable_endpoint && SherpaOnnxOnlineStreamIsEndpoint(recognizer_, stream_)) {
      const std::string text = result_text();
      if (config_.produce_final && !segment_final_emitted_) {
        pending_.push_back({Hypothesis::Kind::Final, text});
        ++stats_.finals;
        segment_final_emitted_ = true;
      }
      // Start a clean sherpa segment after endpoint. Reset also clears the
      // segment-final latch: if endpoint fired during pre-roll, the session
      // discards this final without engine->reset(), and the next segment on
      // this stream must still be able to emit its own final.
      SherpaOnnxOnlineStreamReset(recognizer_, stream_);
      last_text_.clear();
      input_finished_ = false;
      segment_final_emitted_ = false;
      if (endpoint_hint) return;
    }
  }

  if (endpoint_hint && config_.produce_final && !segment_final_emitted_) {
    SherpaOnnxOnlineStreamInputFinished(stream_);
    input_finished_ = true;
    decode_ready(false);
    pending_.push_back({Hypothesis::Kind::Final, result_text()});
    ++stats_.finals;
    segment_final_emitted_ = true;
  }
}

std::vector<Hypothesis> SherpaOnlineEngine::take() {
  std::vector<Hypothesis> out = std::move(pending_);
  pending_.clear();
  return out;
}

void SherpaOnlineEngine::reset() {
  pending_.clear();
  if (recognizer_) recreate_stream();
}

}  // namespace diis::asr
