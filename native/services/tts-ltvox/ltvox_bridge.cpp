// DIIS-owned LtVox bridge TU — see ltvox_bridge.h for scope. Compiled only
// with DIIS_BUILD_LTVOX_TTS=ON against the validated pinned checkout.
#include "ltvox_bridge.h"

#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>

// Upstream engine surface (read-only checkout, include dir added by CMake).
// Include order mirrors main/engine/stream8.cpp so the shared core headers
// see their expected prerequisites.
#include "stream8.h"
#include "tri_voice.h"
#include "core/chotu8.h"
#include "text8.h"
#include "core/acoustic8.h"

namespace {

bool read_whole_file(const std::string& path, std::uint8_t* dst, std::size_t size,
                     std::string& error) {
  const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    error = "cannot open '" + path + "': " + std::strerror(errno);
    return false;
  }
  struct stat info {};
  if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode)) {
    error = "not a regular file: '" + path + "'";
    ::close(fd);
    return false;
  }
  if (static_cast<std::size_t>(info.st_size) != size) {
    error = "size is " + std::to_string(info.st_size) + " bytes, expected " +
            std::to_string(size) + ": '" + path + "'";
    ::close(fd);
    return false;
  }
  std::size_t done = 0;
  while (done < size) {
    const ssize_t n = ::read(fd, dst + done, size - done);
    if (n <= 0) {
      error = "short read on '" + path + "'";
      ::close(fd);
      return false;
    }
    done += static_cast<std::size_t>(n);
  }
  ::close(fd);
  return true;
}

bool has_magic(const std::uint8_t* p, const char* magic) {
  return std::memcmp(p, magic, 8) == 0;
}

std::uint32_t le32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

}  // namespace

// stream8.cpp binds ch8_voice_select() to these extern "C" arrays; the
// firmware normally embeds them through assets.S. Non-const storage so init
// can fill them once; the upstream keeps only const views.
extern "C" {
alignas(16) std::uint8_t ch8_speaker01[diis::tts::ltvox::kSpeakerBytes];
alignas(16) std::uint8_t ch8_speaker02[diis::tts::ltvox::kSpeakerBytes];
alignas(16) std::uint8_t ch8_speaker03[diis::tts::ltvox::kSpeakerBytes];

// ltvox_host_shim/esp_timer.h: steady_clock microseconds, the only upstream
// reference (stream8.cpp ch8_stage_begin/end under CH8_C3_STAGED).
std::int64_t esp_timer_get_time(void) {
  using Clock = std::chrono::steady_clock;
  static const Clock::time_point origin = Clock::now();
  return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - origin).count();
}
}  // extern "C"

namespace diis::tts::ltvox {
namespace {

bool is_under(const std::string& root, const char* prefix, std::size_t len) {
  return root == prefix || (root.size() > len && root.compare(0, len, prefix) == 0 &&
                            root[len] == '/');
}

}  // namespace

bool check_model_path(const std::string& path, std::string& error) {
  char resolved[PATH_MAX];
  if (::realpath(path.c_str(), resolved) == nullptr) {
    error = "cannot resolve path '" + path + "': " + std::strerror(errno);
    return false;
  }
  const std::string real(resolved);
  // ADR-014 / docs/20 §资源与配置: weights must live on persistent storage.
  if (is_under(real, "/tmp", 4) || is_under(real, "/var/tmp", 8)) {
    error = "model path must not be under /tmp or /var/tmp: '" + path + "' (resolves to " + real + ")";
    return false;
  }
  return true;
}

AlignedBlob::~AlignedBlob() { std::free(data_); }

AlignedBlob::AlignedBlob(AlignedBlob&& other) noexcept
    : data_(other.data_), size_(other.size_), path_(std::move(other.path_)) {
  other.data_ = nullptr;
  other.size_ = 0;
}

AlignedBlob& AlignedBlob::operator=(AlignedBlob&& other) noexcept {
  if (this != &other) {
    std::free(data_);
    data_ = other.data_;
    size_ = other.size_;
    path_ = std::move(other.path_);
    other.data_ = nullptr;
    other.size_ = 0;
  }
  return *this;
}

bool AlignedBlob::load(const std::string& path, const char* magic, std::size_t exact_size,
                       std::string& error) {
  if (!check_model_path(path, error)) return false;
  struct stat info {};
  if (::stat(path.c_str(), &info) != 0) {
    error = "stat failed for '" + path + "'";
    return false;
  }
  if (info.st_size <= 0) {
    error = "model file is empty: '" + path + "'";
    return false;
  }
  const std::size_t size = exact_size != 0 ? exact_size : static_cast<std::size_t>(info.st_size);
  if (exact_size != 0 && static_cast<std::size_t>(info.st_size) != exact_size) {
    error = "size is " + std::to_string(info.st_size) + " bytes, expected " +
            std::to_string(exact_size) + ": '" + path + "'";
    return false;
  }
  void* raw = nullptr;
  if (::posix_memalign(&raw, 16, size) != 0 || raw == nullptr) {
    error = "cannot allocate " + std::to_string(size) + " bytes for '" + path + "'";
    return false;
  }
  std::string read_error;
  if (!read_whole_file(path, static_cast<std::uint8_t*>(raw), size, read_error)) {
    std::free(raw);
    error = read_error;
    return false;
  }
  if (!has_magic(static_cast<const std::uint8_t*>(raw), magic)) {
    std::free(raw);
    error = "magic mismatch for '" + path + "': expected " + magic;
    return false;
  }
  std::free(data_);
  data_ = static_cast<std::uint8_t*>(raw);
  size_ = size;
  path_ = path;
  return true;
}

bool load_speaker_tables(const std::string& spk01, const std::string& spk02,
                         const std::string& spk03, std::string& error) {
  const std::string paths[3] = {spk01, spk02, spk03};
  std::uint8_t* tables[3] = {ch8_speaker01, ch8_speaker02, ch8_speaker03};
  for (int i = 0; i < 3; ++i) {
    if (!check_model_path(paths[i], error)) return false;
    std::string io_error;
    if (!read_whole_file(paths[i], tables[i], kSpeakerBytes, io_error)) {
      error = io_error;
      return false;
    }
    if (!has_magic(tables[i], kSpeakerMagics[i])) {
      error = "speaker table " + std::to_string(i + 1) + " magic mismatch in '" + paths[i] +
              "': expected " + kSpeakerMagics[i];
      return false;
    }
  }
  return true;
}

bool validate_model_blobs(const AlignedBlob& acoustic, const AlignedBlob& vocoder,
                          const AlignedBlob& lexicon, std::string& error) {
  // Lexicon: text8.cpp requires CH8LEX01, at least 64 bytes and the stored
  // little-endian u32 at offset 8 to equal the file size.
  if (lexicon.size() < 64 || !has_magic(lexicon.data(), kLexiconMagic) ||
      le32(lexicon.data() + 8) != static_cast<std::uint32_t>(lexicon.size())) {
    error = "lexicon header invalid (magic CH8LEX01 / size field) in '" + lexicon.path() + "'";
    return false;
  }
  using namespace ch8;  // NOLINT — upstream engine namespace (core/acoustic8.h)
  const std::uint8_t* speakers[3] = {ch8_speaker01, ch8_speaker02, ch8_speaker03};
  for (int i = 0; i < 3; ++i) {
    AcousticModel model;
    if (!model.load(acoustic.data(), acoustic.size(), speakers[i], kSpeakerMagics[i])) {
      error = "acoustic.shared rejected by engine loader with speaker 0" + std::to_string(i + 1) +
              " ('" + acoustic.path() + "')";
      return false;
    }
  }
  VocModel voc;
  if (!voc.load(vocoder.data(), vocoder.size())) {
    error = "vocoder rejected by engine loader: '" + vocoder.path() + "'";
    return false;
  }
  return true;
}

}  // namespace diis::tts::ltvox
