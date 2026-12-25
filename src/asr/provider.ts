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
  #utteranceId = "";
  #staleEpochCount = 0;
  #rejectedPushCount = 0;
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

  prime(frames: AudioFrame[]): void {
    if (this.#dead) return;
    const first = frames[0];
    const last = frames.at(-1);
    void this.#connection
      .request("asr.prime", {
        frames: frames.length,
        start_sample: first?.start_sample ?? 0,
        end_sample: last?.end_sample ?? 0,
      })
      .catch(() => undefined);
  }

  claim(utteranceId: string): void {
    if (this.#dead) return;
    this.#utteranceId = utteranceId;
    void this.#connection.request("asr.claim", { utterance_id: utteranceId }).catch(() => undefined);
  }

  push(frame: AudioFrame): "accepted" | "backpressure" {
    if (this.#dead) return "backpressure";
    const result = this.#frames.write(frame);
    if (result !== "accepted") return result;
    void this.#connection
      .request("asr.push", {
        sequence: frame.sequence,
        start_sample: frame.start_sample,
        end_sample: frame.end_sample,
        monotonic_timestamp_ns: frame.monotonic_timestamp_ns,
        generation: frame.generation,
        discontinuity: frame.discontinuity,
        byte_length: frame.data.byteLength,
      })
      .catch(() => {
        this.#rejectedPushCount++;
      });
    return result;
  }

  async finalize(utteranceId: string): Promise<void> {
    if (this.#dead) return;
    await this.#connection.request("asr.finalize", { utterance_id: utteranceId, timeout_ms: 3000 }, 5000);
  }

  release(utteranceId: string): void {
    if (this.#dead) return;
    if (utteranceId === this.#utteranceId) this.#utteranceId = "";
    void this.#connection.request("asr.release", { utterance_id: utteranceId }).catch(() => undefined);
  }

  async reset(): Promise<void> {
    if (this.#dead) return;
    this.#utteranceId = "";
    await this.#connection.request("asr.reset", {});
  }

  events(): AsyncIterable<AsrEvent> {
    return this.#queue;
  }

  async cancel(reason: string): Promise<void> {
    if (this.#dead) return;
    this.#dead = true;
    this.#queue.abort();
    this.#frames.close();
    this.#connection.close();
  }

  async close(): Promise<void> {
    if (this.#dead) {
      this.#queue.close();
      return;
    }
    this.#dead = true;
    try {
      await this.#connection.request("asr.close", {}, 2000);
    } catch {
      // Closing is best effort; the socket teardown below still frees the service.
    } finally {
      this.#queue.close();
      this.#frames.close();
      this.#connection.close();
    }
  }

  #onEvent(message: AsrControlMessage): void {
    if (this.#dead) return;
    const epoch = typeof message.epoch === "number" ? message.epoch : -1;
    if (epoch !== this.epoch) {
      this.#staleEpochCount++;
      return;
    }
    if (message.type === "asr.partial" || message.type === "asr.final") {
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
    }
  }
}
