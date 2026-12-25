import assert from "node:assert/strict";
import { spawn, type ChildProcess } from "node:child_process";
import { existsSync, mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";

import { negotiateOverSocket } from "../../src/audio/control-client.ts";

const serverBin =
  process.env.DIIS_TEST_CONTROL_SERVER ?? "build/native/common/ipc/diis_test_control_server";

async function withServer<T>(fn: (socketPath: string) => Promise<T>): Promise<T> {
  if (!existsSync(serverBin)) {
    throw new Error(`missing test control server: ${serverBin} (build native first)`);
  }
  const dir = mkdtempSync(join(tmpdir(), "diis-ipc-"));
  const socketPath = join(dir, "control.sock");
  const proc: ChildProcess = spawn(serverBin, [socketPath], { stdio: ["ignore", "pipe", "pipe"] });

  await new Promise<void>((resolve, reject) => {
    let output = "";
    proc.stdout?.on("data", (chunk: Buffer) => {
      output += chunk.toString();
      if (output.includes("LISTENING")) resolve();
    });
    proc.on("error", reject);
    proc.on("exit", (code) => {
      if (!output.includes("LISTENING")) reject(new Error(`server exited early: ${code}`));
    });
  });

  try {
    return await fn(socketPath);
  } finally {
    proc.kill();
    rmSync(dir, { recursive: true, force: true });
  }
}

test("accepts a matching hello", async () => {
  const ack = await withServer((socketPath) =>
    negotiateOverSocket(socketPath, {
      protocol_version: "0.3",
      schema_revision: 1,
      role: "voice-runtime",
    }),
  );
  assert.equal(ack.accepted, true);
  assert.equal(ack.protocol_version, "0.3");
  assert.equal(ack.schema_revision, 1);
});

test("rejects a mismatched protocol version", async () => {
  const ack = await withServer((socketPath) =>
    negotiateOverSocket(socketPath, {
      protocol_version: "0.4",
      schema_revision: 1,
      role: "voice-runtime",
    }),
  );
  assert.equal(ack.accepted, false);
  assert.match(ack.reason ?? "", /protocol_version mismatch/);
});

test("rejects a future schema revision", async () => {
  const ack = await withServer((socketPath) =>
    negotiateOverSocket(socketPath, {
      protocol_version: "0.3",
      schema_revision: 2,
      role: "voice-runtime",
    }),
  );
  assert.equal(ack.accepted, false);
  assert.match(ack.reason ?? "", /UNSUPPORTED/);
});
