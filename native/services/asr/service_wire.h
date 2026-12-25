#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "json_lite.h"
#include "session.h"

namespace diis::asr {

bool get_string(const diis::ipc::JsonObject& object, const char* key, std::string& out,
                bool required = true);
bool get_u64(const diis::ipc::JsonObject& object, const char* key, std::uint64_t& out,
             bool required = true, std::uint64_t fallback = 0);
bool get_int(const diis::ipc::JsonObject& object, const char* key, int& out, bool required = true,
             int fallback = 0);
bool get_bool(const diis::ipc::JsonObject& object, const char* key, bool& out, bool fallback = false);

void respond(int fd, const char* type, const diis::ipc::JsonObject& request,
             diis::ipc::JsonObject body);
void reject(int fd, const diis::ipc::JsonObject& request, const std::string& code,
            const std::string& message);
void send_events(int fd, const std::vector<SessionEvent>& events);
const char* state_name(SessionState state);

}  // namespace diis::asr
