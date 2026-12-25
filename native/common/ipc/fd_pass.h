#pragma once

namespace diis::ipc {

// Creates an anonymous memfd (close-on-exec) for the data plane.
int create_memfd(const char* name);

// Sends/receives one file descriptor over a Unix socket via SCM_RIGHTS
// (ADR-008). Returns false / -1 on failure.
bool send_fd(int socket_fd, int fd);
int recv_fd(int socket_fd);

}  // namespace diis::ipc
