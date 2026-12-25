import net from "node:net";

import type { HelloAckMessage, HelloMessage } from "../ipc/handshake.ts";
import { encodeFrame, FrameDecoder } from "../ipc/framing.ts";
import { AsrControlError, isAsrEvent, type AsrControlMessage } from "./protocol.ts";

export type AsrTrace = (direction: "in" | "out", message: unknown) => void;

interface Pending {
  resolve: (message: AsrControlMessage) => void;
  reject: (error: Error) => void;
  timer: NodeJS.Timeout;
}

/** One control-plane UDS connection to diis-asr-service (ADR-008/ADR-019). */
export class AsrControlConnection {
  #socket: net.Socket;
  #decoder = new FrameDecoder();
  #pending = new Map<number, Pending>();
  #nextId = 1;
  #negotiated = false;
  #closed = false;
  #eventHandler: ((message: AsrControlMessage) => void) | null = null;
  #unknownEventHandler: ((message: AsrControlMessage) => void) | null = null;
  #closeHandler: (() => void) | null = null;
  #trace: AsrTrace | undefined;
  #ready: Promise<void>;
  #resolveReady!: () => void;
  #rejectReady!: (error: Error) => void;

  constructor(socketPath: string, hello: HelloMessage, options: { timeoutMs?: number; trace?: AsrTrace } = {}) {
    this.#trace = options.trace;
    this.#ready = new Promise<void>((resolve, reject) => {
      this.#resolveReady = resolve;
      this.#rejectReady = reject;
    });
    this.#socket = net.createConnection({ path: socketPath });
    const timer = setTimeout(() => {
      this.#failPending(new Error("asr control handshake timed out"));
      this.#socket.destroy();
    }, options.timeoutMs ?? 2000);

    this.#socket.on("connect", () => {
      this.#write(hello as unknown as AsrControlMessage);
    });
    this.#socket.on("data", (chunk) => {
      let messages: unknown[];
      try {
        messages = this.#decoder.push(new Uint8Array(chunk));
      } catch (error) {
        this.#failPending(error as Error);
        this.#socket.destroy();
        return;
      }
      for (const message of messages) this.#dispatch(message as AsrControlMessage, timer);
    });
    this.#socket.on("error", (error) => {
      if (!this.#negotiated) {
        clearTimeout(timer);
        this.#rejectReady(error);
      }
      this.#failPending(error);
    });
    this.#socket.on("close", () => {
      clearTimeout(timer);
      this.#closed = true;
      if (!this.#negotiated) this.#rejectReady(new Error("asr control server closed before ack"));
      // Let the session start its one recovery attempt before pending requests
      // reject, so a finalize racing the crash can await the recovery promise.
      this.#closeHandler?.();
      this.#failPending(new Error("asr control connection closed"));
    });
  }

  static async connect(
    socketPath: string,
    options: { timeoutMs?: number; trace?: AsrTrace } = {},
  ): Promise<AsrControlConnection> {
    const connection = new AsrControlConnection(
      socketPath,
      { protocol_version: "0.3", schema_revision: 1, role: "voice-runtime" },
      options,
    );
    await connection.#ready;
    return connection;
  }

  get closed(): boolean {
    return this.#closed;
  }

  onEvent(handler: (message: AsrControlMessage) => void): void {
    this.#eventHandler = handler;
  }

  onUnknownEvent(handler: (message: AsrControlMessage) => void): void {
    this.#unknownEventHandler = handler;
  }

  onClose(handler: () => void): void {
    this.#closeHandler = handler;
  }

  request<T extends AsrControlMessage = AsrControlMessage>(
    type: string,
    fields: Record<string, unknown> = {},
    timeoutMs = 10_000,
  ): Promise<T> {
    if (this.#closed) return Promise.reject(new Error("asr control connection closed"));
    const requestId = this.#nextId++;
    const message = { ...fields, type, request_id: requestId };
    return new Promise<T>((resolve, reject) => {
      const timer = setTimeout(() => {
        this.#pending.delete(requestId);
        reject(new Error(`asr request timed out: ${type}`));
      }, timeoutMs);
      this.#pending.set(requestId, {
        resolve: (response) => resolve(response as T),
        reject,
        timer,
      });
      this.#write(message);
    });
  }

  /** Fire-and-forget request; rejection only updates the caller's counters. */
  send(type: string, fields: Record<string, unknown> = {}): void {
    if (this.#closed) return;
    this.#write({ ...fields, type });
  }

  close(): void {
    this.#closed = true;
    this.#socket.destroy();
    this.#failPending(new Error("asr control connection closed"));
  }

  #write(message: AsrControlMessage): void {
    this.#trace?.("out", message);
    this.#socket.write(Buffer.from(encodeFrame(message)));
  }

  #dispatch(message: AsrControlMessage, handshakeTimer: NodeJS.Timeout): void {
    if (!this.#negotiated) {
      const ack = message as unknown as HelloAckMessage;
      if (!ack.accepted) {
        clearTimeout(handshakeTimer);
        this.#rejectReady(new Error(ack.reason ?? "asr control handshake rejected"));
        this.#socket.destroy();
        return;
      }
      this.#negotiated = true;
      clearTimeout(handshakeTimer);
      this.#resolveReady();
      return;
    }

    this.#trace?.("in", message);
    if (isAsrEvent(message)) {
      this.#eventHandler?.(message);
      return;
    }
    if (message.request_id === undefined) {
      this.#unknownEventHandler?.(message);
      return;
    }
    const requestId = message.request_id;
    if (typeof requestId !== "number") return;
    const pending = this.#pending.get(requestId);
    if (!pending) return;
    this.#pending.delete(requestId);
    clearTimeout(pending.timer);
    if (message.type === "asr.rejected") {
      const code = typeof message.code === "string" ? message.code : "INTERNAL";
      const text = typeof message.message === "string" ? message.message : "request rejected";
      pending.reject(new AsrControlError(code, text));
    } else {
      pending.resolve(message);
    }
  }

  #failPending(error: Error): void {
    for (const [id, pending] of this.#pending) {
      clearTimeout(pending.timer);
      pending.reject(error);
      this.#pending.delete(id);
    }
  }
}
