import { spawn, type ChildProcess } from "node:child_process";
import { existsSync, mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

export interface AsrServiceProcess {
  socketPath: string;
  pid: number | undefined;
  child: ChildProcess;
  stop(): Promise<void>;
}

export interface SpawnAsrServiceOptions {
  bin?: string;
  args?: string[];
  socketPath?: string;
  timeoutMs?: number;
}

/**
 * Starts diis-asr-service and waits for its LISTENING line. The caller owns the
 * child; in production voice-runtime spawns it so the service-owned memfd is
 * reachable through /proc/<pid>/fd.
 */
export async function spawnAsrService(options: SpawnAsrServiceOptions = {}): Promise<AsrServiceProcess> {
  const bin = options.bin ?? process.env.DIIS_ASR_SERVICE_BIN ?? "build/native/services/asr/diis-asr-service";
  if (!existsSync(bin)) {
    throw new Error(`missing diis-asr-service binary: ${bin} (run npm run test:native:model-services)`);
  }
  const directory = options.socketPath ? null : mkdtempSync(join(tmpdir(), "diis-asr-"));
  const socketPath = options.socketPath ?? join(directory!, "asr.sock");
  const child = spawn(bin, ["--socket", socketPath, "--engine", "fake", ...(options.args ?? [])], {
    stdio: ["ignore", "pipe", "pipe"],
  });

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

  await new Promise<void>((resolve, reject) => {
    let output = "";
    const timer = setTimeout(() => {
      reject(new Error(`diis-asr-service did not become ready: ${output}`));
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
      reject(error);
    });
    child.on("exit", (code) => {
      clearTimeout(timer);
      reject(new Error(`diis-asr-service exited before LISTENING (${code}): ${output}`));
    });
  }).catch(async (error: Error) => {
    await stop();
    throw error;
  });

  return { socketPath, pid: child.pid, child, stop };
}
