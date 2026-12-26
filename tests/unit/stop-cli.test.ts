/** Issue #77 (P6-V8): local CLI explicit-stop entry (ADR-013) over the 0600
 * UDS control plane: sends playback.explicit_stop with the requested source,
 * prints the frozen three-field StopReceipt plus CLOCK_MONOTONIC send/receive
 * stamps, and exits nonzero when the socket is unavailable. */
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import net from "node:net";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";

import { encodeFrame, FrameDecoder } from "../../src/ipc/framing.ts";
import { negotiateHello } from "../../src/ipc/handshake.ts";

interface Seen {
  reasons: string[];
  receipts: Array<Record<string, unknown>>;
}

function writeMessage(socket: net.Socket, message: unknown): void {
  if (!socket.destroyed) socket.write(Buffer.from(encodeFrame(message)));
}

async function withMockServer(seen: Seen, fn: (socketPath: string) => Promise<void>): Promise<void> {
  const dir = mkdtempSync(join(tmpdir(), "diis-stop-cli-"));
  const socketPath = join(dir, "control.sock");
  const sockets = new Set<net.Socket>();
  const server = net.createServer((socket) => {
    sockets.add(socket);
    const decoder = new FrameDecoder();
    let helloDone = false;
    socket.on("close", () => sockets.delete(socket));
    socket.on("error", () => sockets.delete(socket));
    socket.on("data", (chunk: Buffer) => {
      for (const raw of decoder.push(new Uint8Array(chunk))) {
        if (typeof raw !== "object" || raw === null || Array.isArray(raw)) continue;
        const message = raw as Record<string, unknown>;
        if (!helloDone) {
          const ack = negotiateHello(message);
          writeMessage(socket, ack);
          helloDone = ack.accepted;
          continue;
        }
        if (message.type !== "playback.explicit_stop") {
          writeMessage(socket, { type: "playback.error", code: "UNSUPPORTED", message: "unexpected" });
          continue;
        }
        const reason = typeof message.reason === "string" ? message.reason : "";
        seen.reasons.push(reason);
        const receipt = {
          playback_tx_id: "tx-stop-cli",
          accepted_ns: "1234567890",
          submitted_frontier: 2880,
        };
        seen.receipts.push(receipt);
        writeMessage(socket, {
          type: "playback.stop_receipt",
          request_id: message.request_id,
          receipt,
          source: reason,
        });
      }
    });
  });
  await new Promise<void>((resolve, reject) => {
    server.once("error", reject);
    server.listen(socketPath, () => resolve());
  });
  try {
    await fn(socketPath);
  } finally {
    for (const socket of sockets) socket.destroy();
    await new Promise<void>((resolve) => server.close(() => resolve()));
    rmSync(dir, { recursive: true, force: true });
  }
}

function runStopCli(args: string[]): Promise<{ code: number | null; stdout: string; stderr: string }> {
  const child = spawn(process.execPath, ["--experimental-strip-types", "src/playback/stop-cli.ts", ...args], {
    stdio: ["ignore", "pipe", "pipe"],
  });
  let stdout = "";
  let stderr = "";
  child.stdout.on("data", (c: Buffer) => { stdout += c.toString("utf8"); });
  child.stderr.on("data", (c: Buffer) => { stderr += c.toString("utf8"); });
  return new Promise((resolve) => {
    child.once("exit", (code) => resolve({ code, stdout, stderr }));
  });
}

test("stop-cli sends explicit_stop and prints the frozen receipt with clock stamps", async () => {
  const seen: Seen = { reasons: [], receipts: [] };
  await withMockServer(seen, async (socketPath) => {
    const out = await runStopCli(["--socket", socketPath, "--reason", "web_button"]);
    assert.equal(out.code, 0, out.stderr);
    const line = out.stdout.trim().split("\n").filter((l) => l.startsWith("{")).pop();
    assert.ok(line, "expected one JSON line on stdout");
    const parsed = JSON.parse(line) as {
      type: string; source: string; sent_ns: string; received_ns: string;
      receipt: { playback_tx_id: string; accepted_ns: string; submitted_frontier: number };
    };
    assert.equal(parsed.type, "playback.stop_receipt");
    assert.equal(parsed.source, "web_button");
    assert.deepEqual(Object.keys(parsed.receipt).sort(),
      ["accepted_ns", "playback_tx_id", "submitted_frontier"]);
    assert.equal(parsed.receipt.playback_tx_id, "tx-stop-cli");
    assert.equal(parsed.receipt.accepted_ns, "1234567890");
    assert.equal(parsed.receipt.submitted_frontier, 2880);
    assert.ok(BigInt(parsed.received_ns) >= BigInt(parsed.sent_ns));
    assert.deepEqual(seen.reasons, ["web_button"]);
  });
});

test("stop-cli exits nonzero when the control socket is missing", async () => {
  const dir = mkdtempSync(join(tmpdir(), "diis-stop-cli-missing-"));
  try {
    const out = await runStopCli(["--socket", join(dir, "absent.sock")]);
    assert.notEqual(out.code, 0);
    assert.match(out.stderr, /ENOENT|connect/i);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
