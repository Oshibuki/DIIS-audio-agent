#include "shared_ring.h"

#include <sys/mman.h>
#include <unistd.h>

namespace diis::audio {

SharedRing::SharedRing(SharedRing&& other) noexcept
    : fd(other.fd), region(other.region), bytes(other.bytes), capacity(other.capacity) {
  other.fd = -1;
  other.region = nullptr;
  other.bytes = 0;
  other.capacity = 0;
}

SharedRing& SharedRing::operator=(SharedRing&& other) noexcept {
  if (this != &other) {
    if (region != nullptr) ::munmap(region, bytes);
    if (fd >= 0) ::close(fd);
    fd = other.fd;
    region = other.region;
    bytes = other.bytes;
    capacity = other.capacity;
    other.fd = -1;
    other.region = nullptr;
    other.bytes = 0;
    other.capacity = 0;
  }
  return *this;
}

SharedRing::~SharedRing() {
  if (region != nullptr) ::munmap(region, bytes);
  if (fd >= 0) ::close(fd);
}

SharedRing create_shared_ring(std::size_t capacity) {
  SharedRing ring;
  ring.capacity = capacity;
  ring.bytes = FrameRing::required_bytes(capacity);
  ring.fd = ::memfd_create("diis-capture-ring", MFD_CLOEXEC);
  if (ring.fd < 0) return ring;
  if (::ftruncate(ring.fd, static_cast<off_t>(ring.bytes)) != 0) {
    ::close(ring.fd);
    ring.fd = -1;
    return ring;
  }
  ring.region = ::mmap(nullptr, ring.bytes, PROT_READ | PROT_WRITE, MAP_SHARED, ring.fd, 0);
  if (ring.region == MAP_FAILED) {
    ring.region = nullptr;
    ::close(ring.fd);
    ring.fd = -1;
    return ring;
  }
  FrameRing::init_region(ring.region, capacity);
  return ring;
}

SharedRing attach_shared_ring(int fd, std::size_t capacity) {
  SharedRing ring;
  ring.fd = fd;
  ring.capacity = capacity;
  ring.bytes = FrameRing::required_bytes(capacity);
  ring.region = ::mmap(nullptr, ring.bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (ring.region == MAP_FAILED) ring.region = nullptr;
  return ring;
}

void unmap_shared_ring(SharedRing& ring, bool close_fd) {
  if (ring.region != nullptr) ::munmap(ring.region, ring.bytes);
  if (close_fd && ring.fd >= 0) ::close(ring.fd);
  ring.region = nullptr;
  ring.fd = -1;
}

}  // namespace diis::audio
