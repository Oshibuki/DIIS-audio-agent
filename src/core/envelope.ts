/**
 * DIIS 0.3 事件信封构造、校验与 fencing 原语。
 * 规范来源：schemas/diis-v0.3.schema.ts、docs/03、docs/17。
 * 仅依赖 Node 内置与契约类型，不 import 厂商 SDK。
 */
import { PROTOCOL_VERSION } from "../../schemas/diis-v0.3.schema.ts";
import type { EventEnvelope } from "../../schemas/diis-v0.3.schema.ts";

/** 0.3 线协议的 Schema 修订版本（initialize/hello 握手携带，P1 冻结初值 1）。 */
export const SCHEMA_REVISION = 1 as const;

/** 已知事件类型白名单；未知类型按兼容策略「忽略并计数」，不得触发状态机跳转。 */
export const KNOWN_EVENT_TYPES = [
  "turn.started", "turn.ended", "turn.cancelled",
  "provider.event", "audio.frame", "asr.partial", "asr.final",
  "tts.audio_ready", "realtime.audio_ready", "agent.event",
  "playback.stop_receipt", "delivery.settled",
] as const;
export type KnownEventType = (typeof KNOWN_EVENT_TYPES)[number];

const NS_PATTERN = /^[0-9]{1,20}$/;

export interface EnvelopeInit<T extends string = string, P = unknown> {
  event_id: string;
  correlation_id: string;
  session_id: string;
  epoch: number;
  monotonic_timestamp_ns: string;
  type: T;
  payload: P;
}

/** 构造带 protocol_version 的信封；不修改入参。 */
export function createEnvelope<T extends string, P>(init: EnvelopeInit<T, P>): EventEnvelope<T, P> {
  return { protocol_version: PROTOCOL_VERSION, ...init };
}

export interface EnvelopeValidation {
  ok: boolean;
  errors: string[];
  known_type: boolean;
}

/** 校验信封：每个必填字段缺失、类型错误、协议版本不符均给出明确错误。 */
export function validateEnvelope(value: unknown): EnvelopeValidation {
  const errors: string[] = [];
  if (typeof value !== "object" || value === null || Array.isArray(value)) {
    return { ok: false, errors: ["envelope must be a non-null object"], known_type: false };
  }
  const v = value as Record<string, unknown>;
  const required = [
    "protocol_version", "event_id", "correlation_id", "session_id",
    "epoch", "monotonic_timestamp_ns", "type", "payload",
  ] as const;
  for (const k of required) {
    if (!(k in v)) errors.push(`missing required field: ${k}`);
  }
  if (v.protocol_version !== PROTOCOL_VERSION) {
    errors.push(`protocol_version must be exactly "${PROTOCOL_VERSION}"`);
  }
  const nonEmpty = ["event_id", "correlation_id", "session_id", "type"] as const;
  for (const k of nonEmpty) {
    if (k in v && (typeof v[k] !== "string" || (v[k] as string).length === 0)) {
      errors.push(`${k} must be a non-empty string`);
    }
  }
  if ("epoch" in v && (typeof v.epoch !== "number" || !Number.isInteger(v.epoch) || v.epoch < 0)) {
    errors.push("epoch must be a non-negative integer");
  }
  if ("monotonic_timestamp_ns" in v && (typeof v.monotonic_timestamp_ns !== "string" || !NS_PATTERN.test(v.monotonic_timestamp_ns))) {
    errors.push("monotonic_timestamp_ns must be a decimal string of 1..20 digits");
  }
  if ("payload" in v && (typeof v.payload !== "object" || v.payload === null || Array.isArray(v.payload))) {
    errors.push("payload must be an object");
  }
  const known_type = typeof v.type === "string" && (KNOWN_EVENT_TYPES as readonly string[]).includes(v.type);
  return { ok: errors.length === 0, errors, known_type };
}

/** 会话级 epoch fencing：小于当前 epoch 的事件一律丢弃并计数。 */
export class EpochFence {
  #epoch: number;
  #staleCount = 0;
  constructor(initial = 0) { this.#epoch = initial; }
  get epoch(): number { return this.#epoch; }
  get stale_epoch_count(): number { return this.#staleCount; }
  /** 会话重建或 Provider 切换时递增。 */
  advance(): number { return ++this.#epoch; }
  accepts(eventEpoch: number): boolean {
    if (!Number.isInteger(eventEpoch) || eventEpoch < this.#epoch) { this.#staleCount++; return false; }
    return true;
  }
}

/** 幂等守卫：同一 key 只放行一次副作用，重复投递计数并返回首次结果。 */
export class IdempotencyGuard<K, R = unknown> {
  #seen = new Map<K, R>();
  #duplicateCount = 0;
  get duplicate_count(): number { return this.#duplicateCount; }
  /** 首次返回 { created: true, value }；重复返回 { created: false, value: 首次结果 }。 */
  run(key: K, produce: () => R): { created: boolean; value: R } {
    if (this.#seen.has(key)) { this.#duplicateCount++; return { created: false, value: this.#seen.get(key) as R }; }
    const value = produce();
    this.#seen.set(key, value);
    return { created: true, value };
  }
  /** 规范化 idempotency_key：(session_id, turn_id, 规范化指令哈希)。 */
  static taskKey(sessionId: string, turnId: string, instructionHash: string): string {
    return `${sessionId}\u0000${turnId}\u0000${instructionHash.trim().toLowerCase()}`;
  }
}

/** 未知事件类型计数器（兼容策略：忽略并计数，不跳转状态机）。 */
export class UnknownTypeCounter {
  #count = 0;
  get unknown_event_type_count(): number { return this.#count; }
  observe(validation: EnvelopeValidation): void {
    if (validation.ok && !validation.known_type) this.#count++;
  }
}
