/**
 * UDS 控制面握手（docs/17 协议与事件兼容策略第 2 条）。
 * 携带 protocol_version（精确 "0.3"）与 schema_revision（0.3 初始冻结值 1）。
 * 消费端 schema_revision 低于生产端时拒绝连接并要求升级，默认不自动剥离字段。
 */
import { PROTOCOL_VERSION } from "../../schemas/diis-v0.3.schema.ts";
import { SCHEMA_REVISION } from "../core/envelope.ts";

export interface HelloMessage {
  protocol_version: string;
  schema_revision: number;
  role: "voice-runtime" | "audio-worker" | "asr-service" | "tts-service" | "control-cli";
}

export interface HelloAckMessage {
  protocol_version: string;
  schema_revision: number;
  accepted: boolean;
  reason?: string;
}

export function negotiateHello(hello: unknown, localRevision = SCHEMA_REVISION): HelloAckMessage {
  const ack = (accepted: boolean, reason?: string): HelloAckMessage =>
    ({ protocol_version: PROTOCOL_VERSION, schema_revision: localRevision, accepted, ...(reason ? { reason } : {}) });
  if (typeof hello !== "object" || hello === null) return ack(false, "INVALID_ARGUMENT: hello must be an object");
  const h = hello as Record<string, unknown>;
  if (h.protocol_version !== PROTOCOL_VERSION) return ack(false, `INVALID_ARGUMENT: protocol_version mismatch (expected "${PROTOCOL_VERSION}")`);
  if (typeof h.schema_revision !== "number" || !Number.isInteger(h.schema_revision) || h.schema_revision < 1) {
    return ack(false, "INVALID_ARGUMENT: schema_revision must be a positive integer");
  }
  if (typeof h.role !== "string" || h.role.length === 0) return ack(false, "INVALID_ARGUMENT: role required");
  if ((h.schema_revision as number) > localRevision) {
    return ack(false, `UNSUPPORTED: producer schema_revision ${h.schema_revision} > consumer ${localRevision}; upgrade required`);
  }
  return ack(true);
}
