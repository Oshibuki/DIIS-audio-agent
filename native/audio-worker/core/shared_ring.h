#pragma once

#include <cstddef>

#include "frame_ring.h"

namespace diis::audio {

struct SharedRing {
  int fd = -1;
  void* region = nullptr;
  std::size_t bytes = 0;
  std::size_t capacity = 0;

  SharedRing() = default;
  SharedRing(const SharedRing&) = delete;
  SharedRing& operator=(const SharedRing&) = delete;
  SharedRing(SharedRing&& other) noexcept;
  SharedRing& operator=(SharedRing&& other) noexcept;
  ~SharedRing();
};

// Creates an anonymous memfd-backed ring, maps it and initialises the layout.
// The returned fd is owned by the caller (passed to consumers via SCM_RIGHTS).
SharedRing create_shared_ring(std::size_t capacity);

// Maps a ring created by the producer (fd received via SCM_RIGHTS).
SharedRing attach_shared_ring(int fd, std::size_t capacity);

void unmap_shared_ring(SharedRing& ring, bool close_fd);

}  // namespace diis::audio
