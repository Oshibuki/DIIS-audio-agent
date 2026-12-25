import test from "node:test";
import assert from "node:assert/strict";
import net from "node:net";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

import { AsrControlConnection } from "../../src/asr/connection.ts";
import { encodeFrame, FrameDecoder } from "../../src/ipc/framing.ts";

test("连接层未知事件类型忽略并计数", async () => {
  const directory = mkdtempSync(join(tmpdir(), "diis-asr-unknown-"));
  const socketPath = join(directory, "control.sock");
  const server = net.createServer((socket) => {
    const decoder = new FrameDecoder();
    let acked = false;
    socket.on("data", (chunk) => {
      for (const _message of decoder.push(new Uint8Array(chunk))) {
        if (acked) continue;
        acked = true;
        socket.write(Buffer.from(encodeFrame({ protocol_version: "0.3", schema_revision: 1, accepted: true })));
        setTimeout(() => {
          if (!socket.destroyed) {
            socket.write(Buffer.from(encodeFrame({ type: "asr.future_event", epoch: 0 })));
          }
        }, 20);
      }
    });
  });
  await new Promise<void>((resolve) => server.listen(socketPath, resolve));
  try {
    const connection = await AsrControlConnection.connect(socketPath);
    const seen = new Promise<string>((resolve) =>
      connection.onUnknownEvent((message) => resolve(String(message.type))),
    );
    assert.equal(await seen, "asr.future_event");
    connection.close();
  } finally {
    server.close();
    rmSync(directory, { recursive: true, force: true });
  }
});
