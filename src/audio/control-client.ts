import net from "node:net";

import { encodeFrame, FrameDecoder } from "../ipc/framing.ts";
import type { HelloAckMessage, HelloMessage } from "../ipc/handshake.ts";

export interface ControlClientOptions {
  timeoutMs?: number;
}

/**
 * Connects to the audio-worker control plane, sends the hello and resolves the
 * negotiated ack. Frames are byte-identical to src/ipc/framing.ts (ADR-008).
 */
export function negotiateOverSocket(
  socketPath: string,
  hello: HelloMessage,
  options: ControlClientOptions = {},
): Promise<HelloAckMessage> {
  const timeoutMs = options.timeoutMs ?? 2000;
  return new Promise((resolve, reject) => {
    const socket = net.createConnection({ path: socketPath });
    const decoder = new FrameDecoder();
    let settled = false;
    let timer: NodeJS.Timeout | undefined;

    const finish = (action: () => void): void => {
      if (settled) return;
      settled = true;
      if (timer) clearTimeout(timer);
      socket.destroy();
      action();
    };

    timer = setTimeout(() => {
      finish(() => reject(new Error("control negotiation timed out")));
    }, timeoutMs);

    socket.on("connect", () => {
      socket.write(Buffer.from(encodeFrame(hello)));
    });
    socket.on("data", (chunk) => {
      let messages: unknown[];
      try {
        messages = decoder.push(new Uint8Array(chunk));
      } catch (error) {
        finish(() => reject(error as Error));
        return;
      }
      if (messages.length > 0) {
        const ack = messages[0] as HelloAckMessage;
        finish(() => resolve(ack));
      }
    });
    socket.on("error", (error) => finish(() => reject(error)));
    socket.on("close", () => {
      finish(() => reject(new Error("control server closed before ack")));
    });
  });
}
