import { spawn, type ChildProcess } from "node:child_process";
import { chmodSync, existsSync, mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

import { TtsControlError } from "./protocol.ts";

export interface TtsServiceProcess {
  socketPath: string;
  pid: number | undefined;
  child: ChildProcess;
  stop(): Promise<void>;
}

export interface SpawnTtsServiceOptions {
  bin?: string;
  args?: string[];
  /** "fake" (default, CI) or "ltvox" (real-engine slices only). */
  engine?: string;
  socketPath?: string;
  timeoutMs?: number;
}

/**
 * Starts diis-tts-ltvox-service and waits for its LISTENING line (symmetric to
 * spawnAsrService, docs/20 §进程与拓扑). The caller owns the child; TtsServiceProvider
 * spawns one process per session so the service-owned memfd stays reachable
 * through /proc/<pid>/fd. When the caller passes socketPath the directory is
 * theirs and never touched here (CODING_STANDARDS §4).
 */
export async function spawnTtsService(
  options: SpawnTtsServiceOptions = {},
): Promise<TtsServiceProcess> {
  const bin =
    options.bin ??
    process.env.DIIS_TTS_SERVICE_BIN ??
    "build/native/services/tts-ltvox/diis-tts-ltvox-service";
  if (!existsSync(bin)) {
    throw new TtsControlError(
      "UNAVAILABLE",
      `missing diis-tts-ltvox-service binary: ${bin} (run npm run test:native:model-services)`,
    );
  }
  const directory = options.socketPath ? null : mkdtempSync(join(tmpdir(), "diis-tts-"));
  const socketPath = options.socketPath ?? join(directory!, "tts.sock");
  if (directory) chmodSync(directory, 0o700); // deterministic 0700 regardless of umask
  const child = spawn(
    bin,
    ["--socket", socketPath, "--engine", options.engine ?? "fake", ...(options.args ?? [])],
    { stdio: ["ignore", "pipe", "pipe"] },
  );

  const stop = async (): Promise<void> => {
    if (child.exitCode === null && child.signalCode === null) {
      child.kill("SIGTERM");
      await new Promise<void>((resolve) => {
        const timer = setTimeout(() => {
          child.kill("SIGKILL");
          resolve();
        }, 1000);
        child.once("exit", () => {
          clearTimeout(timer);
          resolve();
        });
      });
    }
    if (directory) rmSync(directory, { recursive: true, force: true });
  };

  // Executor form is required: readiness resolves from stream listeners that
  // must attach synchronously after spawn.
  await new Promise<void>((resolve, reject) => {
    let output = "";
    const timer = setTimeout(() => {
      reject(new TtsControlError("UNAVAILABLE", `diis-tts-ltvox-service did not become ready: ${output}`));
    }, options.timeoutMs ?? 5000);
    child.stdout?.on("data", (chunk: Buffer) => {
      output += chunk.toString();
      if (output.includes("LISTENING")) {
        clearTimeout(timer);
        resolve();
      }
    });
    child.stderr?.on("data", (chunk: Buffer) => {
      output += chunk.toString();
    });
    child.on("error", (error) => {
      clearTimeout(timer);
      reject(new TtsControlError("UNAVAILABLE", `failed to launch diis-tts-ltvox-service: ${error.message}`));
    });
    child.on("exit", (code) => {
      clearTimeout(timer);
      reject(new TtsControlError("UNAVAILABLE", `diis-tts-ltvox-service exited before LISTENING (${code}): ${output}`));
    });
  }).catch(async (error: Error) => {
    await stop();
    throw error;
  });

  return { socketPath, pid: child.pid, child, stop };
}
