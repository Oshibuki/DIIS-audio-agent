/**
 * 统一故障注入配置（五类正式 Mock 共用，供 P4–P11 复用同一契约套件）。
 * 涵盖三处清单的并集：延迟、超时、丢帧、崩溃、部分结果、迟到事件、乱序 epoch、
 * 重复幂等键、慢消费者、连接失败、能力协商 unknown。
 */
import type { DiisError } from "../../../schemas/diis-v0.3.schema.ts";

export interface FaultInjectionConfig {
  /** 每次操作注入的固定延迟（ms）。 */
  latency_ms?: number;
  /** 延迟超过该阈值时返回 TIMEOUT 错误。 */
  timeout_ms?: number;
  /** 丢帧/丢事件概率 [0,1]，由确定性伪随机序列驱动。 */
  drop_rate?: number;
  /** 在指定操作名上抛错模拟崩溃（如 "open"、"push"、"speak"、"generate"、"connect"、"create"）。 */
  crash_on?: string;
  /** 是否产出 partial 结果（ASR/Realtime/TTS/LLM）。 */
  partial_results?: boolean;
  /** cancel 后仍尝试注入的迟到事件条数（用于验证取消后消费端隔离）。 */
  late_events?: number;
  /** 迟到事件携带的 epoch（用于 epoch fencing 验证）。 */
  late_event_epoch?: number;
  /** 同一事件重复投递次数（用于幂等验证）。 */
  duplicate_events?: number;
  /** 慢消费者：缩小有界队列容量以触发 backpressure。 */
  slow_consumer?: boolean;
  /** 有界队列容量（默认 64，slow_consumer 默认 1）。 */
  queue_capacity?: number;
  /** 连接/打开失败（返回 UNAVAILABLE）。 */
  fail_connect?: boolean;
  /** 确定性随机种子。 */
  seed?: number;
}

export const NO_FAULTS: Readonly<FaultInjectionConfig> = Object.freeze({});

/** 确定性故障运行时：保证契约测试可复现。 */
export class FaultRuntime {
  readonly cfg: FaultInjectionConfig;
  #state: number;
  constructor(cfg: FaultInjectionConfig = NO_FAULTS) {
    this.cfg = cfg;
    this.#state = (cfg.seed ?? 0x9e3779b9) >>> 0;
  }
  get queueCapacity(): number {
    return this.cfg.queue_capacity ?? (this.cfg.slow_consumer ? 1 : 64);
  }
  /** 伪随机 [0,1)。 */
  next(): number {
    this.#state = (Math.imul(1664525, this.#state) + 1013904223) >>> 0;
    return this.#state / 0x100000000;
  }
  shouldDrop(): boolean {
    return this.cfg.drop_rate !== undefined && this.cfg.drop_rate > 0 && this.next() < this.cfg.drop_rate;
  }
  /** 操作前检查：崩溃、连接失败、延迟/超时。返回 DiisError 或抛错。 */
  before(op: string): DiisError | null {
    if (this.cfg.crash_on === op) throw new Error(`CRASH: injected at ${op}`);
    if (this.cfg.fail_connect && (op === "open" || op === "connect" || op === "health" || op === "generate" || op === "create")) {
      return { code: "UNAVAILABLE", message: "injected connect failure", retryable: true };
    }
    const lat = this.cfg.latency_ms ?? 0;
    if (lat > 0) {
      if (this.cfg.timeout_ms !== undefined && lat > this.cfg.timeout_ms) {
        return { code: "TIMEOUT", message: `injected latency ${lat}ms > ${this.cfg.timeout_ms}ms`, retryable: true };
      }
      busyWait(lat);
    }
    return null;
  }
  /** cancel 后是否注入迟到事件（返回条数与 epoch）。 */
  lateEvents(): { count: number; epoch: number | undefined } {
    return { count: this.cfg.late_events ?? 0, epoch: this.cfg.late_event_epoch };
  }
  get duplicateEvents(): number { return this.cfg.duplicate_events ?? 1; }
  get partialResults(): boolean { return this.cfg.partial_results ?? true; }
}

function busyWait(ms: number): void {
  // 注：仅用于注入可观测延迟的短时阻塞；测试配置应控制在毫秒级。
  const end = Date.now() + ms;
  while (Date.now() < end) { /* spin */ }
}
