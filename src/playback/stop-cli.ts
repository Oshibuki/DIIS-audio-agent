/**
 * Local CLI explicit-stop entry (issue #77, ADR-013 second equivalent entry
 * alongside the Web console): sends `playback.explicit_stop` over the 0600 UDS
 * control plane and prints the frozen StopReceipt as one JSON line.
 *
 *   node --experimental-strip-types src/playback/stop-cli.ts \
 *     --socket <control.sock> [--reason non_voice_confirmation]
 *
 * `sent_ns`/`received_ns` are CLOCK_MONOTONIC nanoseconds (process.hrtime) so a
 * caller can compare them with the receipt's `accepted_ns` on the same clock.
 * Never claims physical silence; that fact is recorded separately by the
 * external loopback.
 */
import { PlaybackControlClient } from "./control-client.ts";

interface StopCliOptions {
  socket: string;
  reason: string;
  timeoutMs: number;
}

const USAGE =
  "usage: stop-cli.ts --socket <control.sock> [--reason <source>] [--timeout-ms N]";

function parseArgs(argv: string[]): StopCliOptions {
  let socket: string | undefined;
  let reason = "non_voice_confirmation";
  let timeoutMs = 2000;
  for (let i = 0; i < argv.length; i += 1) {
    const arg = argv[i];
    const next = (): string => {
      const value = argv[i + 1];
      if (value === undefined) throw new Error(`missing value for ${arg}`);
      i += 1;
      return value;
    };
    if (arg === "--socket") socket = next();
    else if (arg === "--reason") reason = next();
    else if (arg === "--timeout-ms") timeoutMs = Number.parseInt(next(), 10);
    else if (arg === "--help" || arg === "-h") {
      console.log(USAGE);
      process.exit(0);
    } else {
      throw new Error(`unknown argument: ${arg}`);
    }
  }
  if (socket === undefined || socket.length === 0) {
    throw new Error("--socket <control.sock> is required");
  }
  if (reason.length === 0) throw new Error("--reason must be non-empty");
  if (!Number.isInteger(timeoutMs) || timeoutMs <= 0) {
    throw new Error("--timeout-ms must be a positive integer");
  }
  return { socket, reason, timeoutMs };
}

async function main(): Promise<number> {
  const opts = parseArgs(process.argv.slice(2));
  const client = await PlaybackControlClient.connect(opts.socket, { timeoutMs: opts.timeoutMs });
  try {
    const sent_ns = process.hrtime.bigint();
    const receipt = await client.explicitStop(opts.reason);
    const received_ns = process.hrtime.bigint();
    console.log(JSON.stringify({
      type: "playback.stop_receipt",
      source: opts.reason,
      sent_ns: sent_ns.toString(),
      received_ns: received_ns.toString(),
      receipt,
    }));
    return 0;
  } finally {
    client.close();
  }
}

main().then(
  (code) => { process.exitCode = code; },
  (error: unknown) => {
    console.error(error instanceof Error ? error.message : String(error));
    console.error(USAGE);
    process.exitCode = 1;
  },
);
