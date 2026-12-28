#pragma once

// DIIS-owned bridge TU for the pinned LtVox ESP32-C3 upstream engine
// (ltvox-esp32c3, Apache-2.0, commit 811d669b07eebcf96c9ad2b72fa022823eeef1c5).
// Everything the upstream expects from the firmware `main`/`assets.S` lives
// here: the ch8_speaker01..03 extern "C" arrays, the esp_timer host shim and
// the blob loading/validation that refuses startup on any mismatch. No
// upstream or Chotu-kit source is copied; this file is written from the
// upstream declarations in main/engine/{stream8,live8,text8,tri_voice}.h.

#include <cstddef>
#include <cstdint>
#include <string>

namespace diis::tts::ltvox {

// Upstream hard constants (main/engine/core/acoustic8.h, text8.cpp).
inline constexpr std::size_t kSpeakerBytes = 12784;
inline constexpr std::size_t kAcousticBytes = 867820;
inline constexpr const char* kSpeakerMagics[3] = {"LV16S201", "LV16S202", "LV16S203"};
inline constexpr const char* kAcousticMagic = "LV16U002";
inline constexpr const char* kVocoderMagic = "N16V32V1";
inline constexpr const char* kLexiconMagic = "CH8LEX01";

// 16-byte aligned read-only model blob loaded from disk. The engine requires
// acoustic/vocoder to be 4-byte aligned (ch8_say_utf8 checks) and the arena
// 8-byte aligned; 16 covers both with headroom.
class AlignedBlob {
 public:
  AlignedBlob() = default;
  ~AlignedBlob();
  AlignedBlob(const AlignedBlob&) = delete;
  AlignedBlob& operator=(const AlignedBlob&) = delete;
  AlignedBlob(AlignedBlob&& other) noexcept;
  AlignedBlob& operator=(AlignedBlob&& other) noexcept;

  // Reads the whole file into freshly aligned storage. Refuses missing or
  // empty files, paths that resolve under /tmp or /var/tmp (ADR-014 拒启
  // discipline), a wrong first-8-byte magic, or a size mismatch when
  // `exact_size` is non-zero. Sets `error` with a diagnosable message.
  bool load(const std::string& path, const char* magic, std::size_t exact_size, std::string& error);

  const std::uint8_t* data() const { return data_; }
  std::size_t size() const { return size_; }
  const std::string& path() const { return path_; }

 private:
  std::uint8_t* data_ = nullptr;
  std::size_t size_ = 0;
  std::string path_;
};

// Fills the ch8_speaker01/02/03 arrays (12,784 bytes each) from the three
// .spk files and validates magic LV16S201/202/203 (docs/20 §桥接符号).
bool load_speaker_tables(const std::string& spk01, const std::string& spk02,
                         const std::string& spk03, std::string& error);

// Full pre-start validation: magic checks for the lexicon header (the file
// stores its own length at offset 8, verified by text8.cpp) plus the engine
// loaders themselves (AcousticModel::load against every speaker table and
// VocModel::load) so a corrupt blob refuses startup instead of surfacing
// as runtime -14 (docs/20 §错误映射).
bool validate_model_blobs(const AlignedBlob& acoustic, const AlignedBlob& vocoder,
                          const AlignedBlob& lexicon, std::string& error);

// Realpath-based /tmp + /var/tmp guard shared with the blob loader.
bool check_model_path(const std::string& path, std::string& error);

}  // namespace diis::tts::ltvox
