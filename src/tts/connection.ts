import net from "node:net";

import { encodeFrame, FrameDecoder } from "../ipc/framing.ts";
import type { HelloAckMessage, HelloMessage } from "../ipc/handshake.ts";
import { isTtsEvent, TtsControlError, type TtsControlMessage } from "./protocol.ts";

export type TtsTrace = (direction: "in" | "out", message: unknown) => void;

interface Pending {
  resolve: (message: TtsControlMessage) => void;
  reject: (error: Error) => void;
  timer: NodeJS.Timeout;
}

/** One control-plane UDS connection to diis-tts-ltvox-service (ADR-008, docs/20). */
export class TtsControlConnection {
  #socket: net.Socket;
  #decoder = new FrameDecoder();
  #pending = new Map<number, Pending>();
  #nextId = 1;
  #negotiated = false;
  #closed = false;
  #eventHandler: ((message: TtsControlMessage) => void) | null = null;
  #unknownEventHandler: ((message: TtsControlMessage) => void) | null = null;
  #closeHandler: (() => void) | null = null;
  #trace: TtsTrace | undefined;
  #ready: Promise<void>;
  #resolveReady!: () => void;
  #rejectReady!: (error: Error) => void;

  constructor(
    socketPath: string,
    hello: HelloMessage,
    options: { timeoutMs?: number; trace?: TtsTrace } = {},
  ) {
    this.#trace = options.trace;
    this.#ready = new Promise<void>((resolve, reject) => {
      this.#resolveReady = resolve;
      this.#rejectReady = reject;
    });
    this.#socket = net.createConnection({ path: socketPath });
    const timer = setTimeout(() => {
      this.#failPending(new Error("tts control handshake timed out"));
      this.#socket.destroy();
    }, options.timeoutMs ?? 2000);

    this.#socket.on("connect", () => {
      this.#write(hello as unknown as TtsControlMessage);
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
      for (const message of messages) this.#dispatch(message as TtsControlMessage, timer);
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
      if (!this.#negotiated) this.#rejectReady(new Error("tts control server closed before ack"));
      // Let the session run its crash-terminal path before pending requests
      // reject, so a speak awaiting the connection sees the right failure.
      this.#closeHandler?.();
      this.#failPending(new Error("tts control connection closed"));
    });
  }

  static async connect(
    socketPath: string,
    options: { timeoutMs?: number; trace?: TtsTrace } = {},
  ): Promise<TtsControlConnection> {
    const connection = new TtsControlConnection(
      socketPath,
      { protocol_version: "0.3", schema_revision: 1, role: "tts-service" },
      options,
    );
    await connection.#ready;
    return connection;
  }

  get closed(): boolean {
    return this.#closed;
  }

  onEvent(handler: (message: TtsControlMessage) => void): void {
    this.#eventHandler = handler;
  }

  onUnknownEvent(handler: (message: TtsControlMessage) => void): void {
    this.#unknownEventHandler = handler;
  }

  onClose(handler: () => void): void {
    this.#closeHandler = handler;
  }

  request<T extends TtsControlMessage = TtsControlMessage>(
    type: string,
    fields: Record<string, unknown> = {},
    timeoutMs = 10_000,
  ): Promise<T> {
    if (this.#closed) return Promise.reject(new Error("tts control connection closed"));
    const requestId = this.#nextId++;
    const message = { ...fields, type, request_id: requestId };
    return new Promise<T>((resolve, reject) => {
      const timer = setTimeout(() => {
        this.#pending.delete(requestId);
        reject(new Error(`tts request timed out: ${type}`));
      }, timeoutMs);
      this.#pending.set(requestId, {
        resolve: (response) => resolve(response as T),
        reject,
        timer,
      });
      this.#write(message);
    });
  }

  close(): void {
    this.#closed = true;
    this.#socket.destroy();
    this.#failPending(new Error("tts control connection closed"));
  }

  #write(message: TtsControlMessage): void {
    this.#trace?.("out", message);
    this.#socket.write(Buffer.from(encodeFrame(message)));
  }

  #dispatch(message: TtsControlMessage, handshakeTimer: NodeJS.Timeout): void {
    if (!this.#negotiated) {
      const ack = message as unknown as HelloAckMessage;
      if (!ack.accepted) {
        clearTimeout(handshakeTimer);
        this.#rejectReady(new Error(ack.reason ?? "tts control handshake rejected"));
        this.#socket.destroy();
        return;
      }
      this.#negotiated = true;
      clearTimeout(handshakeTimer);
      this.#resolveReady();
      return;
    }

    this.#trace?.("in", message);
    if (isTtsEvent(message)) {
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
    if (message.type === "tts.rejected") {
      const code = typeof message.code === "string" ? message.code : "INTERNAL";
      const text = typeof message.message === "string" ? message.message : "request rejected";
      pending.reject(new TtsControlError(code, text));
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
