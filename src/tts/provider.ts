/**
 * TTSProvider backed by real diis-tts-ltvox-service processes (docs/20).
 * Every open() hosts one dedicated child process (RK-13: upstream global-arena
 * isolation is structural, per-session); close()/cancel() reclaim it with
 * SIGTERM→1s→SIGKILL and remove the 0700 temp dir. PCM travels only through
 * the service-owned memfd ring, never through JSON.
 */
import { existsSync } from "node:fs";

import type {
  AudioFormat,
  OpenOptions,
  ProviderCapabilities,
  TTSProvider,
  TTSSession,
  TtsEvent,
  TtsSegment,
  TtsVoice,
} from "../../schemas/diis-v0.3.schema.ts";
import { BoundedQueue } from "../core/queue.ts";
import type { TtsTrace } from "./connection.ts";
import { TtsControlConnection } from "./connection.ts";
import { TtsRingConsumer } from "./frame-ring.ts";
import { resolveTtsLaunchConfig, type TtsLaunchResult, type TtsPathOptions } from "./config.ts";
import { TtsControlError, type RingOkMessage, type TtsControlMessage } from "./protocol.ts";
import { spawnTtsService, type TtsServiceProcess } from "./spawn.ts";

/**
 * Negotiated output set (ADR-020 决策 6, docs/20 §格式协商与重采样): 16k is
 * engine-native, 24k/48k are produced by the service-exit resampler (issue #61).
 * The TS client does zero signal processing — it forwards these bytes as-is.
 */
const PCM16K: AudioFormat = { sample_rate: 16000, channels: 1, format: "s16le" };
const PCM24K: AudioFormat = { sample_rate: 24000, channels: 1, format: "s16le" };
const PCM48K: AudioFormat = { sample_rate: 48000, channels: 1, format: "s16le" };
const OUTPUT_FORMATS: readonly AudioFormat[] = [PCM16K, PCM24K, PCM48K];

/** Upstream voice-tag regex — these labels may never ride inside segment text. */
const VOICE_TAG = /\[(?:01|02|03)\]/;

/** The only voices `ch8_voice_select` accepts (docs/20 §参数校验边界, DEC-P5-001). */
const VOICE_IDS: readonly string[] = ["ltvox-01", "ltvox-02", "ltvox-03"];

export interface TtsServiceProviderOptions extends TtsPathOptions {
  providerId?: string;
  /** "fake" (default CI engine) or "ltvox" (later P5 slices). */
  engine?: string;
  /** Extra service CLI args (fault-injection flags arrive with their slices).
   * Resolved model/blob paths from `resolveTtsLaunchConfig` are prepended here. */
  args?: string[];
  /** Provider-level style 0..3 (docs/20 §声线与语速); forwarded via tts.open. */
  style?: number;
  ringCapacity?: number;
  spawnTimeoutMs?: number;
  trace?: TtsTrace;
}

/** Client-side counters (docs/20 §诊断指标, TS half). */
export interface TtsClientStats {
  received_audio_chunks: number;
  received_audio_bytes: number;
  emitted_segment_done: number;
  received_error_events: number;
  dropped_stale_epoch_events: number;
  ignored_message_count: number;
}

interface SessionTransport {
  connection: TtsControlConnection;
  ring: TtsRingConsumer;
  service: TtsServiceProcess;
}

async function openTtsTransport(
  options: TtsServiceProviderOptions,
  open: OpenOptions & { voice: TtsVoice; format: AudioFormat },
  style: number,
  launch: TtsLaunchResult,
): Promise<SessionTransport> {
  const service = await spawnTtsService({
    bin: launch.bin,
    engine: options.engine,
    args: [...launch.args, ...(options.args ?? [])],
    timeoutMs: options.spawnTimeoutMs,
  });
  let connection: TtsControlConnection | undefined;
  let ring: TtsRingConsumer | undefined;
  try {
    connection = await TtsControlConnection.connect(service.socketPath, {
      timeoutMs: 2000,
      trace: options.trace,
    });
    await connection.request("tts.open", {
      session_id: open.session_id,
      epoch: open.epoch,
      voice_id: open.voice.voice_id,
      style,
      // `open()` has already whitelisted voice.language to zh-CN|en, so the wire
      // message carries the bound voice language verbatim (review P1-4: language is
      // required, never defaulted here).
      language: open.voice.language,
      sample_rate: open.format.sample_rate,
      channels: open.format.channels,
      format: open.format.format,
    });
    const ringOk = await connection.request<RingOkMessage>("tts.ring", {
      has_fd: false,
      capacity: options.ringCapacity ?? 256,
      ring_bytes: 0,
      generation: 1,
    });
    if (ringOk.ring_pid === 0 || ringOk.ring_fd === 0) {
      throw new Error("tts.ring_ok did not carry a service-owned memfd");
    }
    ring = TtsRingConsumer.attach(ringOk.ring_pid, ringOk.ring_fd, ringOk, ringOk.capacity);
    return { connection, ring, service };
  } catch (error) {
    ring?.close();
    connection?.close();
    await service.stop();
    throw error;
  }
}

/**
 * `TTSProvider` over the real service binary. Capability fields are stated
 * honestly for P5-V1: `partial_results:"no"` (no text partials), and
 * `output_formats` lists only what this build actually negotiates.
 */
export class TtsServiceProvider implements TTSProvider {
  readonly kind = "tts";
  readonly id: string;
  #options: TtsServiceProviderOptions;
  #style: number;

  constructor(options: TtsServiceProviderOptions = {}) {
    this.id = options.providerId ?? "tts-ltvox-local";
    this.#options = options;
    this.#style = options.style ?? 1;
  }

  capabilities(): ProviderCapabilities {
    return {
      provider_id: this.id,
      kind: "tts",
      protocol_version: "0.3",
      location: "local",
      streaming: "yes",
      cancellation: "yes",
      session_resume: "no",
      partial_results: "no",
      revision: "yes",
      tool_calling: "no",
      barge_in_signal: "no",
      timestamps: "no",
      text_audio_alignment: "no",
      languages: ["zh-CN", "en"],
      input_formats: [],
      output_formats: [...OUTPUT_FORMATS],
      max_session_seconds: null,
      context_limit_tokens: null,
      resource_profile: { expected_rss_mb: null, needs_gpu: false, needs_network: false },
    };
  }

  async health(signal: AbortSignal): Promise<{ ok: boolean; detail?: string }> {
    if (signal.aborted) return { ok: false, detail: "CANCELLED" };
    const bin =
      this.#options.bin ??
      process.env.DIIS_TTS_SERVICE_BIN ??
      "build/native/services/tts-ltvox/diis-tts-ltvox-service";
    if (!existsSync(bin)) {
      return { ok: false, detail: `missing diis-tts-ltvox-service binary: ${bin}` };
    }
    return { ok: true };
  }

  async open(
    options: OpenOptions & { voice: TtsVoice; format: AudioFormat },
  ): Promise<TTSSession> {
    // Aborting before the child is even spawned is a deterministic cancellation, so
    // it carries the frozen code like every other open() rejection (review P1-6).
    if (options.signal.aborted) throw new TtsControlError("CANCELLED", "open aborted");
    if (!options.voice || typeof options.voice.voice_id !== "string" || options.voice.voice_id.length === 0) {
      throw new TtsControlError("INVALID_ARGUMENT", "voice.voice_id is required");
    }
    // Three fixed voices, nothing else — refused before the child is spawned so an
    // unusable voice can never reach the engine or the event stream.
    if (!VOICE_IDS.includes(options.voice.voice_id)) {
      throw new TtsControlError(
        "UNSUPPORTED",
        `voice.voice_id '${options.voice.voice_id}' unsupported (${VOICE_IDS.join(", ")})`,
      );
    }
    // LtVox exposes no speed control: rate != 1.0 is refused, never faked
    // (docs/20 §能力声明口径, DEC-P5-001).
    if (options.voice.rate !== 1) {
      throw new TtsControlError(
        "UNSUPPORTED",
        `voice.rate ${options.voice.rate} unsupported (LtVox serves 1.0 only)`,
      );
    }
    if (options.voice.language !== "zh-CN" && options.voice.language !== "en") {
      throw new TtsControlError(
        "UNSUPPORTED",
        `voice.language '${options.voice.language}' unsupported (zh-CN, en)`,
      );
    }
    // Reject outside {16k,24k,48k} x 1 x s16le before anything is spawned, so a
    // refused negotiation can never emit a post-open error event (issue #61).
    const format = options.format;
    if (
      !OUTPUT_FORMATS.some(
        (allowed) =>
          allowed.sample_rate === format.sample_rate &&
          allowed.channels === format.channels &&
          allowed.format === format.format,
      )
    ) {
      throw new TtsControlError(
        "UNSUPPORTED",
        `format ${format.sample_rate}/${format.channels}/${format.format} unsupported ` +
          "(negotiated set: 16000/24000/48000 mono s16le)",
      );
    }
    // Resolve the service binary and model/blob paths through the shared portable
    // resolver first, so a bad or `/tmp` path rejects `open()` before a doomed child
    // is ever spawned (docs/20 §可移植配置, review P2-10; issue #57 拒启).
    const launch = resolveTtsLaunchConfig(this.#options);
    if (!launch.ok) {
      throw new TtsControlError("UNAVAILABLE", `invalid diis-tts-ltvox-service configuration: ${launch.error}`);
    }
    const transport = await openTtsTransport(this.#options, options, this.#style, launch);
    try {
      const session = new TtsServiceSession(transport, options, this.id);
      options.signal.addEventListener("abort", () => void session.cancel("aborted"), { once: true });
      return session;
    } catch (error) {
      await transport.service.stop();
      throw error;
    }
  }
}

/** Local mirror of one segment's revision window (docs/20 §段队列与 revision). */
interface SegmentMirror {
  revision: number;
  audioEmitted: boolean;
  done: boolean;
}

/** `TTSSession` bound 1:1 to its service child process (docs/20 §事件映射与身份). */
export class TtsServiceSession implements TTSSession {
  readonly session_id: string;
  readonly epoch: number;
  readonly service: TtsServiceProcess;
  readonly format: AudioFormat;
  #connection: TtsControlConnection;
  #ring: TtsRingConsumer;
  #providerId: string;
  #queue = new BoundedQueue<TtsEvent>(256);
  #segments = new Map<string, SegmentMirror>();
  #attemptSeq = 0;
  #submitWindowClosed = false;
  #endPromise: Promise<void> | null = null;
  #dead = false;
  #closing = false;
  #closePromise: Promise<void> | null = null;
  #terminalError = false;
  #ringClosed = false;
  #cancelPromise: Promise<void> | null = null;
  #streamEndedDone = false;
  // Executor form is required: `tsconfig` targets es2022, where the typed
  // `Promise.withResolvers` does not exist (same shape as TtsControlConnection).
  #streamEnded: Promise<void>;
  #resolveStreamEnded!: () => void;
  #stats: TtsClientStats = {
    received_audio_chunks: 0,
    received_audio_bytes: 0,
    emitted_segment_done: 0,
    received_error_events: 0,
    dropped_stale_epoch_events: 0,
    ignored_message_count: 0,
  };

  constructor(
    transport: SessionTransport,
    options: OpenOptions & { format: AudioFormat },
    providerId: string,
  ) {
    this.session_id = options.session_id;
    this.epoch = options.epoch;
    this.format = options.format;
    this.service = transport.service;
    this.#streamEnded = new Promise<void>((resolve) => { this.#resolveStreamEnded = resolve; });
    this.#connection = transport.connection;
    this.#ring = transport.ring;
    this.#providerId = providerId;
    this.#connection.onEvent((message) => this.#onEvent(message));
    this.#connection.onUnknownEvent(() => {
      this.#stats.ignored_message_count += 1;
    });
    this.#connection.onClose(() => this.#onDisconnect());
  }

  get servicePid(): number | undefined {
    return this.service.pid;
  }

  get clientStats(): Readonly<TtsClientStats> {
    return { ...this.#stats };
  }

  get ringDropped(): number {
    return this.#ringClosed ? 0 : this.#ring.dropped;
  }

  async speak(segment: TtsSegment): Promise<void> {
    if (this.#dead) {
      throw new TtsControlError("INVALID_ARGUMENT", "session is closed or cancelled");
    }
    if (this.#terminalError) {
      throw new TtsControlError("INVALID_ARGUMENT", "session already failed");
    }
    if (this.#submitWindowClosed) {
      throw new TtsControlError(
        "INVALID_ARGUMENT",
        "end() already called; the submit window is closed",
      );
    }
    if (typeof segment.segment_id !== "string" || segment.segment_id.length === 0) {
      throw new TtsControlError("INVALID_ARGUMENT", "segment_id is required");
    }
    if (!Number.isInteger(segment.revision) || segment.revision < 1) {
      throw new TtsControlError("INVALID_ARGUMENT", "revision must be an integer >= 1");
    }
    if (typeof segment.text !== "string" || segment.text.length === 0) {
      throw new TtsControlError("INVALID_ARGUMENT", "text must be a non-empty snapshot");
    }
    if (typeof segment.final !== "boolean") {
      throw new TtsControlError("INVALID_ARGUMENT", "final must be a boolean");
    }
    if (VOICE_TAG.test(segment.text)) {
      throw new TtsControlError(
        "INVALID_ARGUMENT",
        "voice tags [01]/[02]/[03] are reserved and cannot appear in segment text",
      );
    }
    // Local mirror of the revision window (docs/20 §speak() Promise 与 reject
    // 映射). The service stays authoritative: it freezes a segment at its first
    // committed chunk, which this side may not have received yet.
    const known = this.#segments.get(segment.segment_id);
    if (known) {
      if (known.done) {
        throw new TtsControlError(
          "INVALID_ARGUMENT",
          `segment '${segment.segment_id}' already finalized with final=true`,
        );
      }
      if (segment.revision <= known.revision) {
        throw new TtsControlError(
          "INVALID_ARGUMENT",
          `revision ${segment.revision} must exceed the last accepted revision ${known.revision} ` +
            `for segment '${segment.segment_id}'`,
        );
      }
      if (known.audioEmitted) {
        throw new TtsControlError(
          "INVALID_ARGUMENT",
          `revision window closed: segment '${segment.segment_id}' already emitted audio`,
        );
      }
    }
    // Parameter-shaped rejections only reject this Promise; the event stream
    // stays untouched (docs/20 §speak() Promise 与 reject 映射).
    // Record the accepted snapshot before the round trip so a burst of speaks in
    // one tick still sees strictly increasing revisions locally.
    const fallback: SegmentMirror = { revision: 0, audioEmitted: false, done: false };
    const mirror: SegmentMirror = known ?? fallback;
    const previous: SegmentMirror = { ...mirror };
    mirror.revision = segment.revision;
    this.#segments.set(segment.segment_id, mirror);
    try {
      await this.#connection.request(
        "tts.speak",
        {
          segment_id: segment.segment_id,
          revision: segment.revision,
          text: segment.text,
          final: segment.final,
          attempt_id: ++this.#attemptSeq,  // client-generated, strictly increasing
        },
        5000,
      );
    } catch (error) {
      if (known) Object.assign(known, previous);
      else this.#segments.delete(segment.segment_id);
      throw error;
    }
  }

  /**
   * Closes the submit window: every later speak() rejects INVALID_ARGUMENT and
   * the service refuses tts.speak the same way. The accepted queue keeps
   * synthesizing; the service then emits `tts.ended`, which closes the local
   * event stream, and this Promise resolves (docs/20 §tts.end, issue #58). A
   * session that is already terminal (cancel / error / dead child) resolves
   * immediately instead of waiting for a terminator that can never arrive.
   */
  async end(): Promise<void> {
    if (this.#endPromise) return this.#endPromise;
    this.#submitWindowClosed = true;
    this.#endPromise = (async () => {
      if (!this.#dead && !this.#connection.closed) {
        await this.#connection.request("tts.end", {}, 5000).catch(() => undefined);
        await this.#streamEnded;
      }
      this.#closeStream();
    })();
    return this.#endPromise;
  }

  /**
   * Session-level termination (docs/20 §取消与 -15 区分映射, issue #58): the local
   * terminal flag is set synchronously **before** any await, so nothing can be
   * dispatched to the consumer after the Promise resolves; the unconsumed queue is
   * dropped, `tts.cancel` is sent best effort (the service stops dispatching and
   * classifies its in-flight `-15` as a cancel), then the child process and the
   * temp socket dir are reclaimed. Idempotent: a repeat call or an AbortSignal
   * firing after teardown returns the same settled Promise and never throws.
   */
  async cancel(reason: string): Promise<void> {
    if (this.#cancelPromise) return this.#cancelPromise;
    this.#dead = true;
    this.#queue.abort();
    this.#closeStream();
    this.#cancelPromise = (async () => {
      if (!this.#connection.closed) {
        await this.#connection
          .request("tts.cancel", { reason }, 1000)
          .catch(() => undefined);  // 尽力：断连/超时都不得让 cancel 抛
      }
      await this.#teardown();
    })();
    return this.#cancelPromise;
  }

  /**
   * Normal session close: closes the event stream and reclaims the child process
   * and temp files. Idempotent, and after a cancel it is a no-op — no out-of-graph
   * state-machine operation and no further event is produced (docs/20 §会话层状态机
   * 映射: 非 GENERATING 下的 cancel()/close() 均为会话关闭操作).
   */
  close(): Promise<void> {
    if (this.#cancelPromise) return this.#cancelPromise;
    if (this.#closePromise) return this.#closePromise;
    this.#closing = true;
    this.#closePromise = (async () => {
      try {
        if (!this.#connection.closed) {
          await this.#connection.request("tts.close", {}, 2000).catch(() => {});
        }
      } finally {
        this.#dead = true;
        this.#closeStream();
        this.#queue.close();
        await this.#teardown();
      }
    })();
    return this.#closePromise;
  }

  events(): AsyncIterable<TtsEvent> {
    return this.#queue;
  }

  /** Single-shot stream close: unblocks `end()` and the `events()` consumer. */
  #closeStream(): void {
    if (this.#streamEndedDone) return;
    this.#streamEndedDone = true;
    this.#resolveStreamEnded();
  }

  async #teardown(): Promise<void> {
    this.#connection.close();
    if (!this.#ringClosed) {
      this.#ringClosed = true;
      this.#ring.close();
    }
    await this.service.stop();
  }

  #onDisconnect(): void {
    if (this.#dead || this.#closing) return;
    // Child crash / EOF: exactly one terminal UNAVAILABLE, stream ends, and
    // never auto-reconnects to resend delivered audio (CODING_STANDARDS §1/2).
    // #pushTerminalError closes the stream itself, so `end()` settles with it.
    this.#pushTerminalError("UNAVAILABLE", "tts service connection lost", false);
  }

  #pushTerminalError(code: string, message: string, retryable: boolean): void {
    if (this.#terminalError) return;
    this.#terminalError = true;
    this.#stats.received_error_events += 1;
    this.#closeStream();
    this.#queue.push({
      type: "error",
      error: { code: code as never, message, retryable, provider_id: this.#providerId },
      epoch: this.epoch,
    });
    this.#queue.close();
  }

  #onEvent(message: TtsControlMessage): void {
    if (this.#dead) return;
    if (message.epoch !== this.epoch) {
      this.#stats.dropped_stale_epoch_events += 1;
      return;
    }
    if (message.type === "tts.audio_ready") {
      this.#onAudioReady(message);
      return;
    }
    if (message.type === "tts.segment_done") {
      if (typeof message.segment_id !== "string" || typeof message.revision !== "number") {
        this.#stats.ignored_message_count += 1;
        return;
      }
      this.#stats.emitted_segment_done += 1;
      // Identity first (CODING_STANDARDS §3): a committed terminal freezes the
      // segment, so a later revision can only be a caller mistake.
      const mirror = this.#segments.get(message.segment_id);
      if (mirror) {
        mirror.done = true;
        mirror.revision = Math.max(mirror.revision, message.revision);
      } else {
        this.#segments.set(message.segment_id, {
          revision: message.revision,
          audioEmitted: true,
          done: true,
        });
      }
      this.#queue.push({
        type: "segment_done",
        segment_id: message.segment_id,
        revision: message.revision,
        epoch: this.epoch,
      });
      return;
    }
    if (message.type === "tts.error") {
      const code = typeof message.error_code === "string" ? message.error_code : "INTERNAL";
      const text = typeof message.error_message === "string" ? message.error_message : "engine failure";
      this.#pushTerminalError(code, text, message.retryable === true);
      return;
    }
    if (message.type === "tts.ended") {
      // `end()` drain terminator: nothing else ever reaches the stream (docs/20
      // §tts.end — 排空完成后异步下发 tts.ended 并关闭事件流).
      this.#closeStream();
      this.#queue.close();
      return;
    }
    this.#stats.ignored_message_count += 1;
  }

  #onAudioReady(message: TtsControlMessage): void {
    const byteLength = message.byte_length;
    const chunkIndex = message.chunk_index;
    const segmentId = message.segment_id;
    const revision = message.revision;
    if (
      typeof byteLength !== "number" ||
      typeof chunkIndex !== "number" ||
      typeof segmentId !== "string" ||
      typeof revision !== "number"
    ) {
      this.#stats.ignored_message_count += 1;
      return;
    }
    const chunk = this.#ring.readNext();
    if (!chunk || chunk.payloadBytes !== byteLength) {
      // Ring bytes disagree with the control-plane reference: data-plane fault
      // (docs/20 §ring 附着路径), terminal and single.
      this.#pushTerminalError(
        "UNAVAILABLE",
        "ring payload does not match tts.audio_ready byte_length",
        true,
      );
      return;
    }
    this.#stats.received_audio_chunks += 1;
    this.#stats.received_audio_bytes += chunk.payloadBytes;
    // First committed chunk closes this segment's revision window.
    const mirror = this.#segments.get(segmentId);
    if (mirror) mirror.audioEmitted = true;
    else this.#segments.set(segmentId, { revision, audioEmitted: true, done: false });
    this.#queue.push({
      type: "audio",
      segment_id: segmentId,
      revision,
      chunk_index: chunkIndex,
      format: this.format,
      data: chunk.data,
      epoch: this.epoch,
    });
  }
}
