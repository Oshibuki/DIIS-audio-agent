/**
 * P6-V8 (#77) barge-in E4 driver (target machine, real PipeWire device).
 *
 * Cases:
 *   007-008  N>=30 stop trials across low/mid/high staging waterlines. Each
 *            trial starts a fresh diis-barge-in-harness (prime mode) on the
 *            runtime-queried physical Sink + HDA capture source, waits for
 *            READY (external loopback must observe the 2 kHz playback tone at
 *            the physical microphone boundary first), then sends
 *            playback.explicit_stop through the real TS PlaybackControlClient
 *            (same UDS control plane/clock as the Web console/CLI) and records
 *            sent_ns / accepted StopReceipt. The harness itself records the
 *            external-loopback silence point and cutoff ledger identity.
 *   003      Two sessions (Web console HTTP entry and local CLI entry), each
 *            with AEC disabled (health UNAVAILABLE): a continuous 2 kHz tone
 *            plays while 20 acoustic near-end fixture bursts (3 kHz) are played
 *            through the physical default Sink and captured at the HDA
 *            external boundary; then explicit stop through the entry under
 *            test. Gate decisions and the acoustic fixture presence are
 *            verified by the Python analyzer.
 *   smoke    One stop trial per level (calibration only, never scored).
 *
 * Measurement clock: process.hrtime.bigint() (CLOCK_MONOTONIC) and the
 * harness/core steady_clock are the same Linux monotonic clock; the analyzer
 * checks accepted_ns >= sent_ns. No audio is written into the repository; the
 * wrapper chooses a persistent raw directory under XDG_DATA_HOME.
 */
import { spawn, type ChildProcess } from "node:child_process";
import { createHash } from "node:crypto";
import {
  createWriteStream, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync,
  type WriteStream,
} from "node:fs";
import { tmpdir } from "node:os";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import process from "node:process";

import type { StopReceipt } from "../../schemas/diis-v0.3.schema.ts";
import { PlaybackControlClient } from "../../src/playback/control-client.ts";

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "../..");

interface Level {
  name: string;
  prime_frames: number;
}

interface Freeze {
  schema?: string;
  dec?: string;
  recorded_at?: string | null;
  playback_tone_hz: number;
  playback_tone_level: number;
  external_loopback_threshold_dbfs: number;
  silence_hold_ms: number;
  tone_present_dbfs: number;
  tone_present_frames: number;
  stimulus_probe_hz: number;
  stimulus_present_dbfs: number;
  stimulus_amplitude?: number;
  levels: Level[];
  trials_per_level: number;
  interruptions_per_session: number;
  stimulus_duration_ms: number;
  stimulus_gap_ms: number;
  stimulus_window_tail_ms?: number;
  thresholds: Record<string, Record<string, number>>;
}

const DEFAULT_FREEZE: Freeze = {
  schema: "diis.brg-e4-freeze.v1",
  dec: "DEC-P6-005",
  recorded_at: null,
  playback_tone_hz: 4000.0,
  playback_tone_level: 0.9,
  external_loopback_threshold_dbfs: -54.0,
  silence_hold_ms: 50,
  tone_present_dbfs: -52.0,
  tone_present_frames: 3,
  stimulus_probe_hz: 3000.0,
  stimulus_present_dbfs: -56.0,
  stimulus_amplitude: 0.9,
  levels: [
    { name: "low", prime_frames: 40 },
    { name: "mid", prime_frames: 110 },
    { name: "high", prime_frames: 195 },
  ],
  trials_per_level: 10,
  interruptions_per_session: 20,
  stimulus_duration_ms: 250,
  stimulus_gap_ms: 450,
  stimulus_window_tail_ms: 350,
  thresholds: {
    "BRG-003": { auto_interrupts_max: 0 },
    "BRG-007": { p95_ms_max: 50.0, proposed_p95_ms_max: 50.0 },
    "BRG-008": { p95_ms_max: 250.0, proposed_p95_ms_max: 250.0 },
  },
};

interface Args {
  caseName: "003" | "007-008" | "smoke";
  outDir: string;
  summaryDir: string;
  freezePath?: string;
  harnessBin: string;
  sink: string;
  captureSource: string;
  trialsPerLevel?: number;
}

function parseArgs(argv: string[]): Args {
  const args: Args = {
    caseName: "007-008",
    outDir: "",
    summaryDir: "",
    harnessBin: "build/native-brg/audio-worker/diis_barge_in_harness",
    sink: "",
    captureSource: "",
  };
  for (let i = 0; i < argv.length; i += 1) {
    const key = argv[i];
    const value = argv[i + 1];
    if (value === undefined) throw new Error(`missing value for ${key}`);
    i += 1;
    switch (key) {
      case "--case": {
        if (value !== "003" && value !== "007-008" && value !== "smoke") {
          throw new Error(`unknown --case ${value}`);
        }
        args.caseName = value;
        break;
      }
      case "--out-dir": args.outDir = value; break;
      case "--summary-dir": args.summaryDir = value; break;
      case "--freeze": args.freezePath = value; break;
      case "--harness-bin": args.harnessBin = value; break;
      case "--sink": args.sink = value; break;
      case "--capture-source": args.captureSource = value; break;
      case "--trials-per-level": args.trialsPerLevel = Number.parseInt(value, 10); break;
      default: throw new Error(`unknown arg ${key}`);
    }
  }
  if (!args.outDir) throw new Error("--out-dir required");
  if (!args.summaryDir) args.summaryDir = args.outDir;
  if (!args.sink) throw new Error("--sink <node.name> required (runtime-queried)");
  if (!args.captureSource) {
    throw new Error("--capture-source <node.name> required (external loopback HDA capture)");
  }
  if (!existsSync(args.harnessBin)) {
    throw new Error(`harness binary missing: ${args.harnessBin} (build with DIIS_BUILD_PIPEWIRE_BACKEND=ON)`);
  }
  if (args.trialsPerLevel !== undefined &&
      (!Number.isInteger(args.trialsPerLevel) || args.trialsPerLevel < 1)) {
    throw new Error("--trials-per-level must be a positive integer");
  }
  return args;
}

function loadFreeze(path?: string): Freeze {
  const freeze: Freeze = JSON.parse(JSON.stringify(DEFAULT_FREEZE)) as Freeze;
  if (!path) return freeze;
  const data = JSON.parse(readFileSync(path, "utf8")) as Partial<Freeze>;
  return { ...freeze, ...data, thresholds: { ...freeze.thresholds, ...(data.thresholds ?? {}) } };
}

function sleep(ms: number): Promise<void> {
  return new Promise((resolveSleep) => setTimeout(resolveSleep, ms));
}

function errMsg(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

interface ExitInfo {
  code: number | null;
  signal: string | null;
}

class LineProc {
  child: ChildProcess;
  lines: string[] = [];
  stderrChunks: string[] = [];
  exit: ExitInfo | undefined;
  private buf = "";
  private log: WriteStream;

  constructor(command: string, args: string[], logPath: string) {
    this.log = createWriteStream(logPath, { flags: "a" });
    this.child = spawn(command, args, { stdio: ["ignore", "pipe", "pipe"] });
    this.child.stdout?.on("data", (chunk: Buffer) => {
      const text = chunk.toString("utf8");
      this.log.write(text);
      this.buf += text;
      for (;;) {
        const nl = this.buf.indexOf("\n");
        if (nl < 0) break;
        const line = this.buf.slice(0, nl).trimEnd();
        this.buf = this.buf.slice(nl + 1);
        if (line.length > 0) this.lines.push(line);
      }
    });
    this.child.stderr?.on("data", (chunk: Buffer) => {
      const text = chunk.toString("utf8");
      this.log.write(text);
      this.stderrChunks.push(text);
    });
    this.child.on("exit", (code, signal) => {
      this.exit = { code, signal };
      this.log.end();
    });
  }

  async waitLine(pred: (line: string) => boolean, timeoutMs: number, label: string): Promise<string> {
    const deadline = Date.now() + timeoutMs;
    for (;;) {
      const hit = this.lines.find(pred);
      if (hit !== undefined) return hit;
      if (this.exit !== undefined) {
        throw new Error(`${label}: process exited early (code=${this.exit.code}, signal=${this.exit.signal})`);
      }
      if (Date.now() > deadline) throw new Error(`${label}: timed out after ${timeoutMs} ms`);
      await sleep(5);
    }
  }

  async waitExit(timeoutMs: number): Promise<ExitInfo> {
    const deadline = Date.now() + timeoutMs;
    while (this.exit === undefined) {
      if (Date.now() > deadline) {
        await killChild(this.child);
        throw new Error(`process did not exit within ${timeoutMs} ms`);
      }
      await sleep(5);
    }
    return this.exit;
  }

  async killIfAlive(): Promise<void> {
    if (this.exit === undefined) await killChild(this.child);
  }
}

async function killChild(child: ChildProcess): Promise<void> {
  if (child.exitCode !== null || child.signalCode !== null) return;
  child.kill("SIGTERM");
  const exited = await Promise.race([
    new Promise<boolean>((resolveExit) => child.once("exit", () => resolveExit(true))),
    sleep(500).then(() => false),
  ]);
  if (!exited) {
    child.kill("SIGKILL");
    await new Promise<void>((resolveExit) => child.once("exit", () => resolveExit()));
  }
}

function closeClient(client: PlaybackControlClient): void {
  try {
    client.close();
  } catch {
    /* already closed */
  }
}

function writeJson(path: string, value: unknown): void {
  writeFileSync(path, JSON.stringify(value, null, 2) + "\n", "utf8");
}

function harnessArgs(a: Args, f: Freeze, sock: string, dir: string, mode: "prime" | "continuous",
                     primeFrames: number, txId: string, extra: string[] = []): string[] {
  return [
    "--sink", a.sink,
    "--capture-source", a.captureSource,
    "--control-socket", sock,
    "--tx-id", txId,
    "--mode", mode,
    "--prime-frames", String(primeFrames),
    "--aec", "off",
    "--tone-hz", String(f.playback_tone_hz),
    "--tone-level", String(f.playback_tone_level),
    "--silence-threshold-dbfs", String(f.external_loopback_threshold_dbfs),
    "--silence-hold-ms", String(f.silence_hold_ms),
    "--tone-present-dbfs", String(f.tone_present_dbfs),
    "--tone-present-frames", String(f.tone_present_frames),
    "--ledger", join(dir, "ledger.jsonl"),
    "--loopback-jsonl", join(dir, "loopback.jsonl"),
    "--loopback-wav", join(dir, "loopback.wav"),
    "--observation-jsonl", join(dir, "observations.jsonl"),
    "--stats", join(dir, "stats.json"),
    ...extra,
  ];
}

function relFiles(prefix: string): Record<string, string> {
  return {
    stats: `${prefix}/stats.json`,
    ledger: `${prefix}/ledger.jsonl`,
    loopback: `${prefix}/loopback.jsonl`,
    loopback_wav: `${prefix}/loopback.wav`,
    observations: `${prefix}/observations.jsonl`,
    receipt: `${prefix}/receipt.json`,
    log: `${prefix}/harness.log`,
  };
}

async function runStopTrial(a: Args, f: Freeze, socketRoot: string, id: string,
                            level: Level): Promise<Record<string, unknown>> {
  const prefix = `trials/${id}`;
  const dir = join(a.outDir, prefix);
  mkdirSync(dir, { recursive: true });
  const sock = join(socketRoot, `${id}.sock`);
  const tx = `tx-brg-${id}`;
  const args = harnessArgs(a, f, sock, dir, "prime", level.prime_frames, tx,
    ["--max-seconds", "15", "--session-id", id]);
  const proc = new LineProc(a.harnessBin, args, join(dir, "harness.log"));
  try {
    await proc.waitLine((line) => line.startsWith("LISTENING "), 5000, `${id} LISTENING`);
    const client = await PlaybackControlClient.connect(sock, { timeoutMs: 2000 });
    try {
      const readyLine = await proc.waitLine((line) => {
        try {
          const parsed: unknown = JSON.parse(line);
          return typeof parsed === "object" && parsed !== null && "event" in parsed && parsed.event === "ready";
        } catch {
          return false;
        }
      }, 15000, `${id} READY`);
      const ready = JSON.parse(readyLine) as Record<string, unknown>;
      const statusBefore = await client.status();
      const sent_ns = process.hrtime.bigint();
      const receipt = await client.explicitStop("non_voice_confirmation");
      const received_ns = process.hrtime.bigint();
      writeJson(join(dir, "receipt.json"), {
        sent_ns: sent_ns.toString(),
        received_ns: received_ns.toString(),
        receipt,
        status_before_stop: statusBefore,
      });
      closeClient(client);
      const exit = await proc.waitExit(10000);
      const statsPath = join(dir, "stats.json");
      const stats = existsSync(statsPath) ? JSON.parse(readFileSync(statsPath, "utf8")) as Record<string, unknown> : null;
      return {
        id,
        level: level.name,
        prime_frames: level.prime_frames,
        ready_event: ready,
        sent_ns: sent_ns.toString(),
        received_ns: received_ns.toString(),
        receipt,
        status_before_stop: statusBefore,
        harness_exit: exit.code,
        harness_signal: exit.signal,
        files: relFiles(prefix),
        harness_exit_reason: stats ? stats.exit : null,
        ok: exit.code === 0 && receipt !== undefined,
      };
    } finally {
      closeClient(client);
    }
  } finally {
    await proc.killIfAlive();
  }
}

async function run007008(a: Args, f: Freeze): Promise<number> {
  const perLevel = a.trialsPerLevel ?? (a.caseName === "smoke" ? 1 : f.trials_per_level);
  const socketRoot = mkdtempSync(join(tmpdir(), "diis-brg-"));
  const trials: Array<Record<string, unknown>> = [];
  let rc = 0;
  let failures = 0;
  try {
    if (a.caseName === "smoke") {
      for (const level of f.levels) {
        const id = `smoke-${level.name}`;
        try {
          const rec = await runStopTrial(a, f, socketRoot, id, level);
          trials.push(rec);
          if (rec.ok !== true) rc = 1;
        } catch (error) {
          failures += 1;
          trials.push({ id, level: level.name, prime_frames: level.prime_frames, error: errMsg(error), ok: false });
          rc = 1;
        }
        await sleep(150);
      }
    } else {
      const plan: Array<{ level: Level; index: number }> = [];
      for (let i = 0; i < perLevel; i += 1) {
        for (const level of f.levels) plan.push({ level, index: i + 1 });
      }
      for (let k = 0; k < plan.length; k += 1) {
        const { level, index } = plan[k];
        const id = `t${String(k + 1).padStart(2, "0")}-${level.name}-${index}`;
        try {
          const rec = await runStopTrial(a, f, socketRoot, id, level);
          trials.push(rec);
          if (rec.ok !== true) rc = 1;
        } catch (error) {
          failures += 1;
          trials.push({ id, level: level.name, prime_frames: level.prime_frames, error: errMsg(error), ok: false });
          rc = 1;
          if (failures >= 2) {
            console.error(`aborting after ${failures} consecutive trial failures`);
            k = plan.length;
          }
        }
        await sleep(100);
      }
    }
  } finally {
    rmSync(socketRoot, { recursive: true, force: true });
  }
  const driver = {
    test: a.caseName === "smoke" ? "TEST-BRG-007/008 calibration smoke" : "TEST-BRG-007/008",
    env_level: a.caseName === "smoke" ? "E4-smoke" : "E4",
    case: a.caseName === "smoke" ? "smoke" : "007-008",
    freeze_dec: f.dec ?? null,
    freeze_recorded_at: f.recorded_at ?? null,
    sink_node: a.sink,
    capture_source: a.captureSource,
    levels: f.levels,
    trials_per_level: a.caseName === "smoke" ? 1 : perLevel,
    raw_dir_basename: basename(a.outDir),
    trials,
    driver_rc: rc,
  };
  const name = a.caseName === "smoke" ? "EV-BRG-SMOKE-driver.json" : "EV-BRG-007-008-driver.json";
  writeJson(join(a.outDir, name), driver);
  writeJson(join(a.summaryDir, name), driver);
  return rc;
}

function writeStimulusWav(path: string, hz: number, amp: number, durationMs: number,
                          fadeMs: number): Record<string, unknown> {
  const sr = 48000;
  const channels = 2;
  const samples = Math.round((sr * durationMs) / 1000);
  const data = Buffer.alloc(samples * channels * 2);
  const fade = Math.max(1, Math.round((sr * fadeMs) / 1000));
  for (let i = 0; i < samples; i += 1) {
    const env = Math.min(1, i / fade, (samples - 1 - i) / fade);
    const v = amp * env * Math.sin((2 * Math.PI * hz * i) / sr);
    const s = Math.max(-32768, Math.min(32767, Math.round(v * 32767)));
    data.writeInt16LE(s, i * channels * 2);
    data.writeInt16LE(s, i * channels * 2 + 2);
  }
  const header = Buffer.alloc(44);
  header.write("RIFF", 0);
  header.writeUInt32LE(36 + data.length, 4);
  header.write("WAVEfmt ", 8);
  header.writeUInt32LE(16, 16);
  header.writeUInt16LE(1, 20);
  header.writeUInt16LE(channels, 22);
  header.writeUInt32LE(sr, 24);
  header.writeUInt32LE(sr * channels * 2, 28);
  header.writeUInt16LE(channels * 2, 32);
  header.writeUInt16LE(16, 34);
  header.write("data", 36);
  header.writeUInt32LE(data.length, 40);
  const body = Buffer.concat([header, data]);
  writeFileSync(path, body);
  return {
    path_basename: basename(path),
    hz,
    amplitude: amp,
    duration_ms: durationMs,
    sample_rate: sr,
    channels,
    bytes: body.length,
    sha256: createHash("sha256").update(body).digest("hex"),
  };
}

async function runPwPlay(wavPath: string, logPath: string, timeoutMs: number): Promise<void> {
  const child = spawn("pw-play", [wavPath], { stdio: ["ignore", "pipe", "pipe"] });
  let stderr = "";
  child.stderr?.on("data", (c: Buffer) => { stderr += c.toString("utf8"); });
  const { promise, resolve, reject } = Promise.withResolvers<ExitInfo>();
  const timer = setTimeout(() => {
    child.kill("SIGKILL");
    reject(new Error(`pw-play timed out after ${timeoutMs} ms`));
  }, timeoutMs);
  child.once("error", (error) => {
    clearTimeout(timer);
    reject(error);
  });
  child.once("exit", (code, signal) => {
    clearTimeout(timer);
    resolve({ code, signal });
  });
  const exit = await promise;
  writeFileSync(logPath, `pw-play ${basename(wavPath)} exit=${String(exit.code)} ${stderr.trim()}\n`,
    { flag: "a" });
  if (exit.code !== 0) throw new Error(`pw-play failed: exit=${String(exit.code)} ${stderr.trim()}`);
}

function parseListeningUrl(line: string): string {
  const m = line.match(/LISTENING (http:\/\/\S+)/);
  if (!m) throw new Error(`console LISTENING line malformed: ${line}`);
  return m[1].endsWith("/") ? m[1] : `${m[1]}/`;
}

async function run003(a: Args, f: Freeze): Promise<number> {
  const socketRoot = mkdtempSync(join(tmpdir(), "diis-brg-"));
  const fixtureDir = join(a.outDir, "fixtures");
  mkdirSync(fixtureDir, { recursive: true });
  const stimPath = join(fixtureDir, "brg-near-end-3000hz.wav");
  const fixture = writeStimulusWav(stimPath, f.stimulus_probe_hz, f.stimulus_amplitude ?? 0.9,
    f.stimulus_duration_ms, 10);
  const sessions: Array<Record<string, unknown>> = [];
  let rc = 0;
  try {
    for (const entry of ["web", "cli"] as const) {
      const prefix = `sessions/${entry}`;
      const dir = join(a.outDir, prefix);
      mkdirSync(dir, { recursive: true });
      const sock = join(socketRoot, `${entry}.sock`);
      const stimLog = join(dir, "stimulus.log");
      const args = harnessArgs(a, f, sock, dir, "continuous", 0, `tx-brg-003-${entry}`,
        ["--max-seconds", "90", "--session-id", `003-${entry}`,
         "--probe-hz", String(f.stimulus_probe_hz)]);
      const proc = new LineProc(a.harnessBin, args, join(dir, "harness.log"));
      try {
        await proc.waitLine((line) => line.startsWith("LISTENING "), 5000, `003-${entry} LISTENING`);
        await proc.waitLine((line) => {
          try {
            const parsed: unknown = JSON.parse(line);
            return typeof parsed === "object" && parsed !== null && "event" in parsed && parsed.event === "ready";
          } catch {
            return false;
          }
        }, 15000, `003-${entry} READY`);
        await sleep(300);
        const windows: Array<{ index: number; onset_ns: string; offset_ns: string }> = [];
        for (let i = 1; i <= f.interruptions_per_session; i += 1) {
          const onset_ns = process.hrtime.bigint();
          await runPwPlay(stimPath, stimLog, 3000);
          const offset_ns = process.hrtime.bigint();
          windows.push({ index: i, onset_ns: onset_ns.toString(), offset_ns: offset_ns.toString() });
          await sleep(f.stimulus_gap_ms);
        }
        await sleep(150);
        const stClient = await PlaybackControlClient.connect(sock, { timeoutMs: 2000 });
        let statusBefore: unknown;
        try {
          statusBefore = await stClient.status();
        } finally {
          closeClient(stClient);
        }

        let receipt: StopReceipt;
        let sent_ns: bigint;
        let received_ns: bigint;
        let transport: Record<string, unknown>;
        if (entry === "web") {
          const tokenFile = join(dir, "control.token");
          const consoleProc = new LineProc(
            process.execPath,
            ["--experimental-strip-types", join(ROOT, "src/playback/console-cli.ts"),
              "--socket", sock, "--token-file", tokenFile, "--port", "0"],
            join(dir, "console.log"),
          );
          try {
            const listening = await consoleProc.waitLine(
              (line) => line.startsWith("LISTENING "), 5000, "web console LISTENING");
            const url = parseListeningUrl(listening);
            const token = readFileSync(tokenFile, "utf8").trim();
            const headers = { Authorization: `Bearer ${token}` };
            const statusRes = await fetch(`${url}api/status`, { headers });
            const webStatus = await statusRes.json();
            const tSend = process.hrtime.bigint();
            const res = await fetch(`${url}api/stop`, {
              method: "POST",
              headers: { ...headers, "Content-Type": "application/json" },
              body: "{}",
            });
            const tRecv = process.hrtime.bigint();
            const body = await res.json() as { type?: string; receipt?: StopReceipt; source?: string };
            if (res.status !== 200 || body.type !== "playback.stop_receipt" || !body.receipt) {
              throw new Error(`web /api/stop failed: status=${res.status} body=${JSON.stringify(body)}`);
            }
            receipt = body.receipt;
            sent_ns = tSend;
            received_ns = tRecv;
            transport = {
              entry: "web_console_http",
              http_status: res.status,
              web_status_http_status: statusRes.status,
              web_status_before_stop: webStatus,
              source: body.source ?? null,
            };
          } finally {
            await consoleProc.killIfAlive();
            rmSync(tokenFile, { force: true });
          }
        } else {
          const stopProc = new LineProc(
            process.execPath,
            ["--experimental-strip-types", join(ROOT, "src/playback/stop-cli.ts"),
              "--socket", sock, "--reason", "non_voice_confirmation"],
            join(dir, "stop-cli.log"),
          );
          let stopExit: ExitInfo;
          let outLine = "";
          try {
            stopExit = await stopProc.waitExit(5000);
            outLine = stopProc.lines.filter((l) => l.startsWith("{")).pop() ?? "";
          } finally {
            await stopProc.killIfAlive();
          }
          if (stopExit.code !== 0 || !outLine) {
            throw new Error(`stop-cli failed: exit=${String(stopExit.code)} stderr=${stopProc.stderrChunks.join("").trim()}`);
          }
          const parsed = JSON.parse(outLine) as {
            receipt?: StopReceipt; sent_ns?: string; received_ns?: string; source?: string;
          };
          if (!parsed.receipt || !parsed.sent_ns || !parsed.received_ns) {
            throw new Error(`stop-cli output incomplete: ${outLine}`);
          }
          receipt = parsed.receipt;
          sent_ns = BigInt(parsed.sent_ns);
          received_ns = BigInt(parsed.received_ns);
          transport = {
            entry: "local_cli",
            cli_exit_code: stopExit.code,
            source: parsed.source ?? null,
          };
        }

        const exit = await proc.waitExit(10000);
        const statsPath = join(dir, "stats.json");
        const stats = existsSync(statsPath) ? JSON.parse(readFileSync(statsPath, "utf8")) as Record<string, unknown> : null;
        writeJson(join(dir, "receipt.json"), {
          sent_ns: sent_ns.toString(),
          received_ns: received_ns.toString(),
          receipt,
          status_before_stop: statusBefore,
          transport,
        });
        sessions.push({
          entry,
          source: "non_voice_confirmation",
          windows,
          sent_ns: sent_ns.toString(),
          received_ns: received_ns.toString(),
          receipt,
          status_before_stop: statusBefore,
          transport,
          harness_exit: exit.code,
          harness_signal: exit.signal,
          files: relFiles(prefix),
          harness_exit_reason: stats ? stats.exit : null,
          ok: exit.code === 0,
        });
        if (exit.code !== 0) rc = 1;
      } catch (error) {
        rc = 1;
        sessions.push({ entry, error: errMsg(error), ok: false });
      } finally {
        await proc.killIfAlive();
      }
      await sleep(250);
    }
  } finally {
    rmSync(socketRoot, { recursive: true, force: true });
  }
  const driver = {
    test: "TEST-BRG-003",
    env_level: "E4",
    case: "003",
    freeze_dec: f.dec ?? null,
    freeze_recorded_at: f.recorded_at ?? null,
    sink_node: a.sink,
    capture_source: a.captureSource,
    aec: "off",
    fixture,
    raw_dir_basename: basename(a.outDir),
    sessions,
    driver_rc: rc,
  };
  writeJson(join(a.outDir, "EV-BRG-003-driver.json"), driver);
  writeJson(join(a.summaryDir, "EV-BRG-003-driver.json"), driver);
  return rc;
}

async function main(): Promise<number> {
  const argv = process.argv.slice(2);
  if (argv.includes("--help") || argv.includes("-h")) {
    console.log("usage: brg-e4-driver.ts --case 003|007-008|smoke --out-dir <raw> "
      + "[--summary-dir <dir>] [--freeze <json>] --harness-bin <bin> "
      + "--sink <node.name> --capture-source <node.name> [--trials-per-level N]");
    return 0;
  }
  const args = parseArgs(argv);
  mkdirSync(args.outDir, { recursive: true });
  mkdirSync(args.summaryDir, { recursive: true });
  const freeze = loadFreeze(args.freezePath);
  console.log(`P6-V8 E4 driver case=${args.caseName} out=${basename(args.outDir)} `
    + `sink=${args.sink} capture=${args.captureSource}`);
  if (args.caseName === "003") return await run003(args, freeze);
  return await run007008(args, freeze);
}

main().then(
  (code) => { process.exitCode = code; },
  (error: unknown) => {
    console.error(errMsg(error));
    process.exitCode = 1;
  },
);
