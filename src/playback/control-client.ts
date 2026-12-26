/**
 * P6 playback control-plane client (issue #75): framed JSON over a local UDS
 * (ADR-008 framing + hello handshake). The client is transport-honest: query
 * (`status`), stop (`explicitStop` -> frozen StopReceipt), physical-silence
 * record, and asynchronous event delivery (`nextEvent`/`takeEvents`) all go
 * over one high-priority control connection.
 */
import net from "node:net";

import { PROTOCOL_VERSION, type StopReceipt } from "../../schemas/diis-v0.3.schema.ts";
import { SCHEMA_REVISION } from "../core/envelope.ts";
import { encodeFrame, FrameDecoder } from "../ipc/framing.ts";
import {
  parsePlaybackControlStatus, parsePlaybackEvent, parsePlaybackPhysicalSilence,
  parseStopReceipt, PlaybackControlError,
} from "./types.ts";
import type {
  PlaybackControlBackend, PlaybackControlEvent, PlaybackControlStatus,
  PlaybackPhysicalSilence,
} from "./types.ts";

export interface PlaybackControlClientOptions {
  timeoutMs?: number;
}

interface PendingRequest {
  resolve: (message: Record<string, unknown>) => void;
  reject: (error: Error) => void;
  timer: NodeJS.Timeout;
}

interface EventWaiter {
  resolve: (event: PlaybackControlEvent) => void;
  reject: (error: Error) => void;
  timer: NodeJS.Timeout;
}

const isRecord = (value: unknown): value is Record<string, unknown> =>
  typeof value === "object" && value !== null && !Array.isArray(value);

export class PlaybackControlClient {
  #socket: net.Socket;
  #decoder = new FrameDecoder();
  #timeoutMs: number;
  #nextRequestId = 1;
  #pending = new Map<number, PendingRequest>();
  #events: PlaybackControlEvent[] = [];
  #eventWaiters: EventWaiter[] = [];
  #closed = false;
  #closeError: Error | undefined;

  constructor(socket: net.Socket, timeoutMs: number) {
    this.#socket = socket;
    this.#timeoutMs = timeoutMs;
    socket.on("data", (chunk: Buffer) => {
      let messages: unknown[];
      try {
        messages = this.#decoder.push(new Uint8Array(chunk));
      } catch (error) {
        this.#fail(error instanceof Error ? error : new Error(String(error)));
        return;
      }
      for (const message of messages) this.#handleMessage(message);
    });
    socket.on("error", (error) => this.#fail(error));
    socket.on("close", () => this.#fail(new Error("playback control connection closed")));
  }

  static async connect(
    socketPath: string,
    options: PlaybackControlClientOptions = {},
  ): Promise<PlaybackControlClient> {
    const timeoutMs = options.timeoutMs ?? 2000;
    const socket = net.createConnection({ path: socketPath });
    await new Promise<void>((resolve, reject) => {
      const timer = setTimeout(() => {
        socket.destroy();
        reject(new Error("playback control connection timed out"));
      }, timeoutMs);
      socket.once("connect", () => {
        clearTimeout(timer);
        resolve();
      });
      socket.once("error", (error) => {
        clearTimeout(timer);
        reject(error);
      });
    });

    let ack: { raw: unknown; extra: unknown[] };
    try {
      ack = await new Promise<{ raw: unknown; extra: unknown[] }>((resolve, reject) => {
        const decoder = new FrameDecoder();
        const timer = setTimeout(() => {
          cleanup();
          socket.destroy();
          reject(new Error("playback control handshake timed out"));
        }, timeoutMs);
        const onData = (chunk: Buffer): void => {
          try {
            const messages = decoder.push(new Uint8Array(chunk));
            if (messages.length > 0) {
              cleanup();
              resolve({ raw: messages[0], extra: messages.slice(1) });
            }
          } catch (error) {
            cleanup();
            socket.destroy();
            reject(error instanceof Error ? error : new Error(String(error)));
          }
        };
        const onError = (error: Error): void => {
          cleanup();
          reject(error);
        };
        const onClose = (): void => {
          cleanup();
          reject(new Error("playback control server closed during handshake"));
        };
        const cleanup = (): void => {
          clearTimeout(timer);
          socket.off("data", onData);
          socket.off("error", onError);
          socket.off("close", onClose);
        };
        socket.on("data", onData);
        socket.once("error", onError);
        socket.once("close", onClose);
        socket.write(Buffer.from(encodeFrame({
          protocol_version: PROTOCOL_VERSION,
          schema_revision: SCHEMA_REVISION,
          role: "control-cli",
        })));
      });
    } catch (error) {
      socket.destroy();
      throw error;
    }

    const ackMessage = ack.raw;
    if (!isRecord(ackMessage) || ackMessage.accepted !== true) {
      socket.destroy();
      const reason = isRecord(ackMessage) && typeof ackMessage.reason === "string"
        ? ackMessage.reason : "control hello rejected";
      throw new PlaybackControlError("UNSUPPORTED", reason);
    }
    const client = new PlaybackControlClient(socket, timeoutMs);
    for (const extra of ack.extra) client.#handleMessage(extra);
    return client;
  }

  #fail(error: Error): void {
    if (this.#closed) return;
    this.#closed = true;
    this.#closeError = error;
    for (const pending of this.#pending.values()) {
      clearTimeout(pending.timer);
      pending.reject(error);
    }
    this.#pending.clear();
    for (const waiter of this.#eventWaiters) {
      clearTimeout(waiter.timer);
      waiter.reject(error);
    }
    this.#eventWaiters = [];
  }

  #pushEvent(event: PlaybackControlEvent): void {
    const waiter = this.#eventWaiters.shift();
    if (waiter) {
      clearTimeout(waiter.timer);
      waiter.resolve(event);
    } else {
      this.#events.push(event);
    }
  }

  #handleMessage(message: unknown): void {
    if (!isRecord(message)) return;
    const type = message.type;
    // Responses with request_id are correlated first: the physical-silence
    // response intentionally shares its type with the event envelope.
    if (typeof message.request_id === "number" && this.#pending.has(message.request_id)) {
      const pending = this.#pending.get(message.request_id) as PendingRequest;
      this.#pending.delete(message.request_id);
      clearTimeout(pending.timer);
      if (type === "playback.error") {
        const code = typeof message.code === "string" ? message.code : "INTERNAL";
        const text = typeof message.message === "string" ? message.message : "control error";
        pending.reject(new PlaybackControlError(code, text));
      } else {
        pending.resolve(message);
      }
      return;
    }
    if (type === "playback.stop_accepted" || type === "playback.physical_silence") {
      try {
        this.#pushEvent(parsePlaybackEvent(message));
      } catch (error) {
        this.#fail(error instanceof Error ? error : new Error(String(error)));
      }
    }
  }

  #request(payload: Record<string, unknown>): Promise<Record<string, unknown>> {
    if (this.#closed) {
      return Promise.reject(this.#closeError ?? new Error("playback control client closed"));
    }
    const requestId = this.#nextRequestId++;
    return new Promise<Record<string, unknown>>((resolve, reject) => {
      const timer = setTimeout(() => {
        this.#pending.delete(requestId);
        reject(new Error("playback control request timed out"));
      }, this.#timeoutMs);
      this.#pending.set(requestId, { resolve, reject, timer });
      try {
        this.#socket.write(Buffer.from(encodeFrame({ ...payload, request_id: requestId })));
      } catch (error) {
        clearTimeout(timer);
        this.#pending.delete(requestId);
        reject(error instanceof Error ? error : new Error(String(error)));
      }
    });
  }

  async status(): Promise<PlaybackControlStatus> {
    const response = await this.#request({ type: "playback.status" });
    if (response.type !== "playback.status") {
      throw new PlaybackControlError("UNEXPECTED", `unexpected response type: ${String(response.type)}`);
    }
    return parsePlaybackControlStatus(response.status);
  }

  async explicitStop(reason = "non_voice_confirmation"): Promise<StopReceipt> {
    const response = await this.#request({ type: "playback.explicit_stop", reason });
    if (response.type !== "playback.stop_receipt") {
      throw new PlaybackControlError("UNEXPECTED", `unexpected response type: ${String(response.type)}`);
    }
    return parseStopReceipt(response.receipt);
  }

  async recordPhysicalSilence(
    method: "device_reported" | "external_loopback",
    observedNs: string,
  ): Promise<PlaybackPhysicalSilence> {
    const response = await this.#request({
      type: "playback.record_physical_silence",
      method,
      observed_ns: observedNs,
    });
    if (response.type !== "playback.physical_silence") {
      throw new PlaybackControlError("UNEXPECTED", `unexpected response type: ${String(response.type)}`);
    }
    return parsePlaybackPhysicalSilence(response.physical_silence);
  }

  /** Drain events already delivered on the control connection. */
  takeEvents(): PlaybackControlEvent[] {
    const out = this.#events;
    this.#events = [];
    return out;
  }

  nextEvent(timeoutMs = this.#timeoutMs): Promise<PlaybackControlEvent> {
    const queued = this.#events.shift();
    if (queued) return Promise.resolve(queued);
    if (this.#closed) {
      return Promise.reject(this.#closeError ?? new Error("playback control client closed"));
    }
    return new Promise<PlaybackControlEvent>((resolve, reject) => {
      const waiter = {
        resolve: (event: PlaybackControlEvent) => resolve(event),
        reject,
        timer: setTimeout(() => {
          const index = this.#eventWaiters.indexOf(waiter);
          if (index >= 0) this.#eventWaiters.splice(index, 1);
          reject(new Error("timed out waiting for playback control event"));
        }, timeoutMs),
      };
      this.#eventWaiters.push(waiter);
    });
  }

  close(): void {
    this.#fail(new Error("playback control client closed"));
    this.#socket.destroy();
  }
}

/** Backend adapter used by the Web console: one query/stop per UDS round trip. */
export class UdsPlaybackControlBackend implements PlaybackControlBackend {
  #socketPath: string;
  #timeoutMs: number;

  constructor(socketPath: string, timeoutMs = 2000) {
    this.#socketPath = socketPath;
    this.#timeoutMs = timeoutMs;
  }

  async status(): Promise<PlaybackControlStatus> {
    const client = await PlaybackControlClient.connect(this.#socketPath, { timeoutMs: this.#timeoutMs });
    try {
      return await client.status();
    } finally {
      client.close();
    }
  }

  async explicitStop(reason = "non_voice_confirmation"): Promise<StopReceipt> {
    const client = await PlaybackControlClient.connect(this.#socketPath, { timeoutMs: this.#timeoutMs });
    try {
      return await client.explicitStop(reason);
    } finally {
      client.close();
    }
  }
}
