#pragma once

#include <string>

namespace diis::ipc {

constexpr int kLocalSchemaRevision = 1;

struct HelloAck {
  std::string protocol_version;
  int schema_revision = kLocalSchemaRevision;
  bool accepted = false;
  std::string reason;
};

HelloAck negotiate_hello(const std::string& json, int local_revision = kLocalSchemaRevision);
std::string hello_ack_to_json(const HelloAck& ack);

}  // namespace diis::ipc
