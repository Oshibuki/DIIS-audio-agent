/**
 * Local Web console launcher (issue #75, ADR-013).
 *   node --experimental-strip-types src/playback/console-cli.ts \
 *     --socket <control.sock> --token-file <run/control.token> [--port 0]
 *   node --experimental-strip-types src/playback/console-cli.ts \
 *     --demo --token-file <run/control.token> [--port 0]
 * `--socket` connects to the native playback control server over its 0600 UDS;
 * `--demo` uses the in-memory mock backend. Bind is always 127.0.0.1 (other
 * values are refused by startPlaybackConsole).
 */
import { join } from "node:path";

import { MockPlaybackControl } from "../testing/mocks/mock-playback-control.ts";
import { UdsPlaybackControlBackend } from "./control-client.ts";
import type { PlaybackControlBackend } from "./types.ts";
import { startPlaybackConsole } from "./web-console.ts";

interface CliOptions {
  socket?: string;
  demo: boolean;
  tokenFile?: string;
  bind: string;
  port: number;
}

const USAGE = [
  "usage: console-cli.ts (--socket <control.sock> | --demo)",
  "       [--token-file <run/control.token>] [--port 0] [--bind 127.0.0.1]",
].join("\n");

function parseArgs(argv: string[]): CliOptions {
  const opts: CliOptions = { demo: false, bind: "127.0.0.1", port: 0 };
  for (let i = 0; i < argv.length; i += 1) {
    const arg = argv[i];
    const next = (): string => {
      const value = argv[i + 1];
      if (value === undefined) throw new Error(`missing value for ${arg}`);
      i += 1;
      return value;
    };
    if (arg === "--socket") opts.socket = next();
    else if (arg === "--demo") opts.demo = true;
    else if (arg === "--token-file") opts.tokenFile = next();
    else if (arg === "--bind") opts.bind = next();
    else if (arg === "--port") opts.port = Number.parseInt(next(), 10);
    else if (arg === "--help" || arg === "-h") {
      console.log(USAGE);
      process.exit(0);
    } else {
      throw new Error(`unknown argument: ${arg}`);
    }
  }
  if ((opts.socket === undefined) === !opts.demo) {
    throw new Error("choose exactly one backend: --socket <path> or --demo");
  }
  if (!Number.isInteger(opts.port) || opts.port < 0 || opts.port > 65535) {
    throw new Error("--port must be an integer in [0, 65535]");
  }
  if (opts.tokenFile === undefined && process.env.DIIS_ROOT) {
    opts.tokenFile = join(process.env.DIIS_ROOT, "run", "control.token");
  }
  if (opts.tokenFile === undefined) {
    throw new Error("--token-file is required (or set DIIS_ROOT so ${DIIS_ROOT}/run/control.token resolves)");
  }
  return opts;
}

async function main(): Promise<void> {
  const opts = parseArgs(process.argv.slice(2));
  let backend: PlaybackControlBackend;
  let mode: string;
  if (opts.demo) {
    backend = new MockPlaybackControl({
      playback_tx_id: "tx-demo-1",
      has_session: true,
      playing: true,
      aec_health: "CONVERGED",
      near_end: "NEAR_END",
      gate_reason: "OK",
      last_interrupt: false,
      reverse_generation: 1,
      submitted_frontier: 4800,
      clock: () => process.hrtime.bigint(),
    });
    mode = "mock";
  } else {
    backend = new UdsPlaybackControlBackend(opts.socket as string);
    mode = `uds:${opts.socket}`;
  }
  const handle = await startPlaybackConsole({
    backend,
    tokenFile: opts.tokenFile as string,
    bind: opts.bind,
    port: opts.port,
  });
  console.log(`LISTENING ${handle.url} bind=${handle.bind} backend=${mode} token_file=${opts.tokenFile}`);
  const shutdown = (): void => {
    void handle.close().finally(() => process.exit(0));
  };
  process.once("SIGINT", shutdown);
  process.once("SIGTERM", shutdown);
}

main().catch((error) => {
  console.error(error instanceof Error ? error.message : String(error));
  console.error(USAGE);
  process.exit(1);
});
