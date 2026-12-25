import type {
  ASRProvider,
  ASRSession,
  AsrEvent,
  AudioFormat,
  AudioFrame,
  DiisError,
  ErrorCode,
  OpenOptions,
  ProviderCapabilities,
  SampleRange,
} from "../../schemas/diis-v0.3.schema.ts";
import { BoundedQueue } from "../core/queue.ts";
import { AsrControlConnection, type AsrTrace } from "./connection.ts";
import { AttachedFrameRing } from "./frame-ring.ts";
import type { AsrControlMessage, RingOkMessage } from "./protocol.ts";

const PCM16K: AudioFormat = { sample_rate: 16000, channels: 1, format: "s16le" };
const PCM48K2: AudioFormat = { sample_rate: 48000, channels: 2, format: "s16le" };

export interface AsrServiceProviderOptions {
  socketPath: string;
  providerId?: string;
  input?: AudioFormat;
  sourceId?: string;
  ringCapacity?: number;
  generation?: number;
  trace?: AsrTrace;
}

/**
 * `ASRProvider` backed by the real diis-asr-service process (docs/18).
 * Capabilities match the design document field by field; `session_resume` is
 * honestly `no` because P4 does not resume recognition across process loss.
 */
export class AsrServiceProvider implements ASRProvider {
  readonly kind = "asr";
  readonly id: string;
  #socketPath: string;
  #input: AudioFormat;
  #sourceId: string;
  #ringCapacity: number;
  #generation: number;
  #trace: AsrTrace | undefined;

  constructor(options: AsrServiceProviderOptions) {
    this.id = options.providerId ?? "asr-local";
    this.#socketPath = options.socketPath;
    this.#input = options.input ?? PCM16K;
    this.#sourceId = options.sourceId ?? "mic";
    this.#ringCapacity = options.ringCapacity ?? 512;
    this.#generation = options.generation ?? 0;
    this.#trace = options.trace;
  }

  capabilities(): ProviderCapabilities {
    return {
      provider_id: this.id,
      kind: "asr",
      protocol_version: "0.3",
      location: "local",
      streaming: "yes",
      cancellation: "yes",
      session_resume: "no",
      partial_results: "yes",
      revision: "yes",
      tool_calling: "no",
      barge_in_signal: "no",
      timestamps: "yes",
      text_audio_alignment: "no",
      languages: ["zh-CN", "en"],
      input_formats: [PCM16K, PCM48K2],
      output_formats: [],
      max_session_seconds: null,
      context_limit_tokens: null,
      resource_profile: { expected_rss_mb: null, needs_gpu: false, needs_network: false },
    };
  }

  async health(signal: AbortSignal): Promise<{ ok: boolean; detail?: string }> {
    if (signal.aborted) return { ok: false, detail: "CANCELLED" };
    let connection: AsrControlConnection | undefined;
    try {
      connection = await AsrControlConnection.connect(this.#socketPath, { timeoutMs: 2000 });
      await connection.request("asr.stats", {}, 2000);
      return { ok: true };
    } catch (error) {
      return { ok: false, detail: (error as Error).message };
    } finally {
      connection?.close();
    }
  }

  async open(options: OpenOptions): Promise<ASRSession> {
    if (options.signal.aborted) throw new Error("CANCELLED: open aborted");
    const connection = await AsrControlConnection.connect(this.#socketPath, { trace: this.#trace });
    try {
      await connection.request("asr.open", {
        session_id: options.session_id,
        epoch: options.epoch,
        language: options.language ?? "zh-CN",
      });
      const ring = await connection.request<RingOkMessage>("asr.ring", {
        has_fd: false,
        capacity: this.#ringCapacity,
        ring_bytes: 0,
        source_id: this.#sourceId,
        generation: this.#generation,
        sample_rate: this.#input.sample_rate,
        channels: this.#input.channels,
      });
      if (ring.ring_pid === 0 || ring.ring_fd === 0) {
        throw new Error("asr.ring_ok did not carry a service-owned memfd");
      }
      const frames = AttachedFrameRing.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
      const session = new AsrServiceSession(connection, frames, options, this.id);
      options.signal.addEventListener("abort", () => void session.cancel("aborted"), { once: true });
      return session;
    } catch (error) {
      connection.close();
      throw error;
    }
  }
}

class AsrServiceSession implements ASRSession {
  readonly session_id: string;
  readonly epoch: number;
  #connection: AsrControlConnection;
  #frames: AttachedFrameRing;
  #queue = new BoundedQueue<AsrEvent>(256);
  #dead = false;
  #closing = false;
  #closePromise: Promise<void> | null = null;
  #framesClosed = false;
  #staleEpochCount = 0;
  #rejectedPushCount = 0;
  #discontinuityCount = 0;
  #unknownEventCount = 0;
  #providerId: string;

  constructor(connection: AsrControlConnection, frames: AttachedFrameRing, options: OpenOptions, providerId: string) {
    this.session_id = options.session_id;
    this.epoch = options.epoch;
    this.#connection = connection;
    this.#frames = frames;
    this.#providerId = providerId;
    connection.onEvent((message) => this.#onEvent(message));
  }

  get stale_epoch_count(): number {
    return this.#staleEpochCount;
  }

  get rejected_push_count(): number {
    return this.#rejectedPushCount;
  }

  get discontinuity_count(): number {
    return this.#discontinuityCount;
  }

  get unknown_event_type_count(): number {
    return this.#unknownEventCount;
  }

  prime(frames: AudioFrame[]): void {
    if (this.#dead || this.#closing) return;
    // Only the most recent 2 s window is useful; the service trims again.
    const window = frames.slice(-Math.min(200, this.#frames.capacity));
    let written = 0;
    let first: AudioFrame | undefined;
    let last: AudioFrame | undefined;
    for (const frame of window) {
      const result = this.#frames.write(frame);
      if (!result.written) break;
      first ??= frame;
      last = frame;
      written++;
    }
    void this.#connection
      .request("asr.prime", {
        frames: written,
        start_sample: first?.start_sample ?? 0,
        end_sample: last?.end_sample ?? 0,
      })
      .catch(() => undefined);
  }

  claim(utteranceId: string): void {
    if (this.#dead || this.#closing) return;
    void this.#connection.request("asr.claim", { utterance_id: utteranceId }).catch(() => undefined);
  }

  push(frame: AudioFrame): "accepted" | "backpressure" {
    if (this.#dead || this.#closing) return "backpressure";
    const result = this.#frames.write(frame);
    if (!result.written) return "backpressure";
    void this.#connection
      .request("asr.push", {
        sequence: frame.sequence,
        start_sample: frame.start_sample,
        end_sample: frame.end_sample,
        monotonic_timestamp_ns: frame.monotonic_timestamp_ns,
        generation: frame.generation,
        epoch: this.epoch,
        discontinuity: frame.discontinuity,
        backpressure: result.status === "backpressure",
        byte_length: frame.data.byteLength,
      })
      .catch(() => {
        this.#rejectedPushCount++;
      });
    return result.status;
  }

  async finalize(utteranceId: string): Promise<void> {
    if (this.#dead || this.#closing) return;
    await this.#connection.request("asr.finalize", { utterance_id: utteranceId, timeout_ms: 3000 }, 5000);
  }

  release(utteranceId: string): void {
    if (this.#dead || this.#closing) return;
    void this.#connection.request("asr.release", { utterance_id: utteranceId }).catch(() => undefined);
  }

  async reset(): Promise<void> {
    if (this.#dead || this.#closing) return;
    await this.#connection.request("asr.reset", {}, 2000);
    this.#queue.clear();
  }

  events(): AsyncIterable<AsrEvent> {
    return this.#queue;
  }

  async cancel(reason: string): Promise<void> {
    if (this.#dead) return;
    this.#dead = true;
    this.#closing = true;
    this.#queue.abort();
    this.#closeFrames();
    this.#connection.close();
  }

  async close(): Promise<void> {
    if (this.#dead) {
      this.#queue.close();
      return;
    }
    if (this.#closePromise) return this.#closePromise;
    // Graceful close keeps events the service produced before it saw asr.close:
    // the response is ordered after them, so they are dispatched before #dead.
    this.#closing = true;
    this.#closePromise = (async () => {
      try {
        await this.#connection.request("asr.close", {}, 2000);
      } catch {
        // Closing is best effort; the socket teardown below still frees the service.
      } finally {
        this.#dead = true;
        this.#queue.close();
        this.#closeFrames();
        this.#connection.close();
      }
    })();
    return this.#closePromise;
  }

  #closeFrames(): void {
    if (this.#framesClosed) return;
    this.#framesClosed = true;
    this.#frames.close();
  }

  #onEvent(message: AsrControlMessage): void {
    if (this.#dead) return;
    const epoch = typeof message.epoch === "number" ? message.epoch : -1;
    if (epoch !== this.epoch) {
      this.#staleEpochCount++;
      return;
    }
    if (message.type === "asr.partial" || message.type === "asr.final") {
      // AsrEvent 是 P1 冻结类型，没有 discontinuity 字段；缺口由 range 的采样
      // 跳变与 discontinuity_count 诊断暴露，不修改公开契约。
      if (message.discontinuity === true) this.#discontinuityCount++;
      const range: SampleRange = {
        source_id: String(message.source_id),
        generation: Number(message.generation),
        start_sample: Number(message.start_sample),
        end_sample: Number(message.end_sample),
      };
      this.#queue.push({
        type: message.type === "asr.final" ? "final" : "partial",
        utterance_id: String(message.utterance_id),
        revision: Number(message.revision),
        text: String(message.text),
        range,
        epoch,
      });
    } else if (message.type === "asr.error") {
      const error: DiisError = {
        code: (typeof message.error_code === "string" ? message.error_code : "INTERNAL") as ErrorCode,
        message: typeof message.error_message === "string" ? message.error_message : "asr error",
        retryable: message.retryable === true,
        provider_id: this.#providerId,
      };
      this.#queue.push({ type: "error", error, epoch });
    } else {
      // docs/17: unknown event types are ignored but must be counted.
      this.#unknownEventCount++;
    }
  }
}
