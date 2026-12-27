/**
 * P6-V8/V10 (#77/#79) barge-in E4 driver (target machine, real PipeWire device).
 *
 * Cases:
 *   001      3 x 10 min pure-echo rounds with AEC apm (continuous real-TTS PCM
 *            playback material, DEC-P6-010; independent ledger/observations per
 *            round, restart segment on auto stop inside a round).
 *   002      50 zh-barge-true speech interruptions (>=5 s apart) with AEC apm;
 *            each trial injects the recorded clip through the physical default
 *            Sink and records annotation + external-loopback artifacts.
 *   009      >=2 h continuous playback + zh-barge non-voice/background loop
 *            (statistical report item, no PASS threshold).
 *   010      3 volumes x 2 distances x 10 sentences = 60 cell interruption matrix.
 *   007-008  N>=30 stop trials across low/mid/high staging waterlines. Each
 *            trial starts a fresh diis-barge-in-harness (prime mode) on the
 *            runtime-queried physical Sink + HDA capture source, waits for
 *            READY (external loopback must observe the 4 kHz instrument probe
 *            at the physical microphone boundary first), then sends
 *            playback.explicit_stop through the real TS PlaybackControlClient
 *            (same UDS control plane/clock as the Web console/CLI) and records
 *            sent_ns / accepted StopReceipt. The harness itself records the
 *            external-loopback silence point and cutoff ledger identity.
 *   003      Two sessions (Web console HTTP entry and local CLI entry), each
 *            with AEC disabled (health UNAVAILABLE): a continuous 4 kHz
 *            instrument-probe tone plays while 20 acoustic near-end fixture
 *            bursts (3 kHz) are played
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
import { spawn, spawnSync, type ChildProcess } from "node:child_process";
import { createHash } from "node:crypto";
import {
  appendFileSync, closeSync, createWriteStream, existsSync, mkdirSync, mkdtempSync, openSync,
  readFileSync, readSync, rmSync, statSync, writeFileSync, type WriteStream,
} from "node:fs";
import { homedir, tmpdir } from "node:os";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import process from "node:process";

import type { StopReceipt } from "../../schemas/diis-v0.3.schema.ts";
import { PlaybackControlClient } from "../../src/playback/control-client.ts";
import { simLinksSettled } from "./brg-e4-sim-links.ts";
import {
  defaultTtsModelDir, defaultTtsPcmDir, ensureTtsPlaybackPcm, validateTtsPlaybackSpec,
  type TtsPlaybackArgs, type TtsPlaybackMaterial, type TtsPlaybackSpec,
} from "./brg-e4-tts.ts";

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "../..");

interface Level {
  name: string;
  prime_frames: number;
}

interface V10Stimulus {
  baseline_ms: number;
  present_delta_db: number;
  window_tail_ms: number;
}

interface V10ScheduleSlot {
  id: string;
  take: string;
}

interface V10Condition {
  volume: string;
  distance_m: number;
  take: string;
}

interface V10Freeze {
  dec: string;
  recorded_at: string;
  aec: string;
  min_near_end_ms: number;
  energy_enter_dbfs?: number;
  energy_exit_dbfs?: number;
  gap_max_missing_frames?: number;
  convergence_timeout_ms: number;
  max_observation_gap_ms: number;
  stimulus: V10Stimulus;
  tts_playback?: TtsPlaybackSpec;
  samples: {
    "BRG-001": {
      rounds: number;
      round_seconds: number;
      restart_segment_on_auto_stop?: boolean;
      playback_material?: string;
    };
    "BRG-002": {
      interruptions: number;
      min_gap_seconds: number;
      schedule: V10ScheduleSlot[];
    };
    "BRG-009": {
      min_playback_seconds: number;
      bin_seconds: number;
      interference_subsets: string[];
      interference_items: number;
      interference_take: string;
      interference_gap_ms: number;
      min_loop_rounds: number;
    };
    "BRG-010": {
      cells_total: number;
      sentences: string[];
      volume_levels: string[];
      distances_m: number[];
      conditions: V10Condition[];
      spl_required?: boolean;
    };
  };
}

interface Freeze {
  schema?: string;
  dec?: string;
  recorded_at?: string | null;
  v10?: V10Freeze;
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
  caseName: "001" | "002" | "003" | "007-008" | "009" | "010" | "smoke";
  outDir: string;
  summaryDir: string;
  freezePath?: string;
  harnessBin: string;
  sink: string;
  captureSource: string;
  trialsPerLevel?: number;
  corpusRoot: string;
  takesPath: string;
  splPath?: string;
  ttsServiceBin: string;
  ttsModelDir: string;
  ttsPcmDir: string;
  /** Explicit E3 software-simulation branch (DEC-P6-013): relabels evidence,
   * routes near-end playback to the simulated mic sink and never claims E4. */
  simulation: boolean;
  simNearEndSink: string;
}

function driverEnvLevel(a: Args, smoke = false): string {
  if (a.simulation) return smoke ? "E3-sim-smoke" : "E3-sim";
  return smoke ? "E4-smoke" : "E4";
}

function nearEndTarget(a: Args): string | undefined {
  if (!a.simulation) return undefined;
  if (!a.simNearEndSink) {
    throw new Error("--simulation requires --capture-source <sim-mic>.monitor or --sim-near-end-sink");
  }
  return a.simNearEndSink;
}

function defaultCorpusRoot(): string {
  const base = process.env.XDG_DATA_HOME && process.env.XDG_DATA_HOME.length > 0
    ? process.env.XDG_DATA_HOME
    : join(homedir(), ".local", "share");
  return join(base, "diis", "corpus", "zh-barge");
}

function parseArgs(argv: string[]): Args {
  const corpusRoot = defaultCorpusRoot();
  const args: Args = {
    caseName: "007-008",
    outDir: "",
    summaryDir: "",
    harnessBin: "build/native-brg/audio-worker/diis_barge_in_harness",
    sink: "",
    captureSource: "",
    corpusRoot,
    takesPath: join(corpusRoot, "takes.json"),
    ttsServiceBin: process.env.DIIS_TTS_SERVICE_BIN ??
      "build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service",
    ttsModelDir: defaultTtsModelDir(),
    ttsPcmDir: defaultTtsPcmDir(),
    simulation: false,
    simNearEndSink: "",
  };
  for (let i = 0; i < argv.length; i += 1) {
    const key = argv[i];
    if (key === "--simulation") {
      args.simulation = true;
      continue;
    }
    const value = argv[i + 1];
    if (value === undefined) throw new Error(`missing value for ${key}`);
    i += 1;
    switch (key) {
      case "--case": {
        if (!["001", "002", "003", "007-008", "009", "010", "smoke"].includes(value)) {
          throw new Error(`unknown --case ${value}`);
        }
        args.caseName = value as Args["caseName"];
        break;
      }
      case "--out-dir": args.outDir = value; break;
      case "--summary-dir": args.summaryDir = value; break;
      case "--freeze": args.freezePath = value; break;
      case "--harness-bin": args.harnessBin = value; break;
      case "--sink": args.sink = value; break;
      case "--capture-source": args.captureSource = value; break;
      case "--trials-per-level": args.trialsPerLevel = Number.parseInt(value, 10); break;
      case "--corpus-root": args.corpusRoot = value; break;
      case "--takes": args.takesPath = value; break;
      case "--spl-json": args.splPath = value; break;
      case "--tts-service-bin": args.ttsServiceBin = value; break;
      case "--tts-model-dir": args.ttsModelDir = value; break;
      case "--tts-pcm-dir": args.ttsPcmDir = value; break;
      case "--sim-near-end-sink": args.simNearEndSink = value; break;
      default: throw new Error(`unknown arg ${key}`);
    }
  }
  if (args.simulation && !args.simNearEndSink && args.captureSource.endsWith(".monitor")) {
    args.simNearEndSink = args.captureSource.slice(0, -".monitor".length);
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

/** 001/002/009/010 inherit the formal v10 freeze unchanged (DEC-P6-008/009/010). */
function inheritFormalV10(freeze: Freeze): Freeze {
  if (freeze.v10) return freeze;
  const formalPath = join(ROOT, "evidence", "p6", "brg-e4-freeze.json");
  if (!existsSync(formalPath)) return freeze;
  const formal = JSON.parse(readFileSync(formalPath, "utf8")) as Partial<Freeze>;
  if (formal.v10) freeze.v10 = formal.v10;
  return freeze;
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
                     primeFrames: number, txId: string, extra: string[] = [],
                     aec: "off" | "apm" = "off"): string[] {
  const v10 = f.v10;
  return [
    "--sink", a.sink,
    "--capture-source", a.captureSource,
    "--control-socket", sock,
    "--tx-id", txId,
    "--mode", mode,
    "--prime-frames", String(primeFrames),
    "--aec", aec,
    "--energy-enter", String(v10?.energy_enter_dbfs ?? -40.0),
    "--energy-exit", String(v10?.energy_exit_dbfs ?? -50.0),
    "--gap-max-missing-frames", String(v10?.gap_max_missing_frames ?? 20),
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

function ttsArgs(a: Args): TtsPlaybackArgs {
  return {
    ttsServiceBin: a.ttsServiceBin,
    ttsModelDir: a.ttsModelDir,
    ttsPcmDir: a.ttsPcmDir,
  };
}

function requireTtsPlayback(v10: V10Freeze): TtsPlaybackSpec {
  return validateTtsPlaybackSpec(v10.tts_playback);
}

function ttsHarnessArgs(tts: TtsPlaybackSpec, pcmPath: string): string[] {
  return [
    "--pcm", pcmPath,
    "--ready-metric", "rms",
    "--silence-metric", "rms",
    "--rms-baseline-frames", String(tts.ready_baseline_frames),
    "--rms-ready-delta-db", String(tts.ready_delta_db),
    "--rms-ready-frames", String(tts.ready_hold_frames),
    "--rms-silence-delta-db", String(tts.silence_delta_db),
  ];
}

async function preparePlaybackMaterial(a: Args, v10: V10Freeze): Promise<{
  tts: TtsPlaybackSpec;
  material: TtsPlaybackMaterial;
}> {
  const tts = requireTtsPlayback(v10);
  const material = await ensureTtsPlaybackPcm(ttsArgs(a), tts);
  return { tts, material };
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
    env_level: driverEnvLevel(a, a.caseName === "smoke"),
    case: a.caseName === "smoke" ? "smoke" : "007-008",
    simulation: a.simulation,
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

async function relinkPwPlayToSink(targetSink: string, logPath: string): Promise<void> {
  // `pw-play --target=0` never auto-links, so the physical default Sink is not
  // touched. Link OUR transient pw-play stream ports to the simulated mic sink
  // as soon as they appear (same own-stream relink discipline as
  // tts-playback-selftest.sh / brg-e4-sim-relink.py). Mono zh-barge WAVs expose
  // `pw-play:output_MONO`; stereo fixtures expose output_FL/output_FR.
  const deadline = Date.now() + 1500;
  let sourcePorts: string[] = [];
  for (;;) {
    const listed = spawnSync("pw-link", ["-o"], { encoding: "utf8", timeout: 1000 });
    const ports = new Set((listed.stdout ?? "").split("\n").map((line) => line.trim()));
    if (ports.has("pw-play:output_FL") && ports.has("pw-play:output_FR")) {
      sourcePorts = ["pw-play:output_FL", "pw-play:output_FR"];
      break;
    }
    if (ports.has("pw-play:output_MONO")) {
      sourcePorts = ["pw-play:output_MONO"];
      break;
    }
    if (Date.now() > deadline) throw new Error("pw-play output ports did not appear");
    await sleep(2);
  }
  const links: Array<[string, string]> = sourcePorts.length === 1
    ? [
      ["pw-play:output_MONO", `${targetSink}:playback_FL`],
      ["pw-play:output_MONO", `${targetSink}:playback_FR`],
    ]
    : [
      ["pw-play:output_FL", `${targetSink}:playback_FL`],
      ["pw-play:output_FR", `${targetSink}:playback_FR`],
    ];
  for (const [outPort, inPort] of links) {
    const result = spawnSync("pw-link", [outPort, inPort],
      { encoding: "utf8", timeout: 1000 });
    if (result.status !== 0) {
      throw new Error(`pw-link ${outPort} -> ${inPort} failed: `
        + `${result.stderr ?? ""}`.trim());
    }
  }
  appendFileSync(logPath, `sim-relink pw-play ${sourcePorts.join(",")} -> ${targetSink}:playback_{FL,FR}\n`);
}

async function playWav(wavPath: string, logPath: string, timeoutMs: number,
                       targetSink?: string): Promise<ExitInfo> {
  const child = spawn("pw-play", targetSink ? ["--target=0", wavPath] : [wavPath],
    { stdio: ["ignore", "pipe", "pipe"] });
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
  let relinkError: unknown = null;
  const relinkPromise = targetSink
    ? relinkPwPlayToSink(targetSink, logPath).catch((error: unknown) => {
      relinkError = error;
      child.kill("SIGTERM");
    })
    : Promise.resolve();
  const exit = await promise;
  await relinkPromise;
  if (relinkError !== null) throw relinkError;
  writeFileSync(logPath, `pw-play ${basename(wavPath)} `
    + `${targetSink ? `--target=0 relink=${targetSink} ` : ""}exit=${String(exit.code)} `
    + `${stderr.trim()}\n`, { flag: "a" });
  return exit;
}

async function runPwPlay(wavPath: string, logPath: string, timeoutMs: number,
                         targetSink?: string): Promise<void> {
  const exit = await playWav(wavPath, logPath, timeoutMs, targetSink);
  if (exit.code !== 0) throw new Error(`pw-play failed: exit=${String(exit.code)}`);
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
          await runPwPlay(stimPath, stimLog, 3000, nearEndTarget(a));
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
    env_level: driverEnvLevel(a),
    case: "003",
    simulation: a.simulation,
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

interface TakeEntry {
  id: string;
  subset: string;
  category?: string;
  take: string;
  file: string;
  duration_ms: number;
  sha256: string;
  bytes: number;
  sample_rate: number;
  channels: number;
  synthetic: boolean;
}

interface TakesManifest {
  manifest_kind?: string;
  takes?: TakeEntry[];
}

interface ResolvedClip {
  path: string;
  clip: Record<string, unknown>;
  subset: string;
}

interface HarnessSession {
  proc: LineProc;
  sock: string;
  dir: string;
  prefix: string;
  files: Record<string, string>;
  statsPath: string;
  tail: JsonlTail;
}

function requireV10(f: Freeze): V10Freeze {
  if (!f.v10 || typeof f.v10 !== "object") {
    throw new Error("freeze file has no v10 block (evidence/p6/brg-e4-freeze.json, DEC-P6-008)");
  }
  return f.v10;
}

function loadTakesManifest(path: string, simulation = false): Map<string, TakeEntry> {
  if (!existsSync(path)) throw new Error(`takes manifest missing: ${path}`);
  const manifest = JSON.parse(readFileSync(path, "utf8")) as TakesManifest;
  const allowed = manifest.manifest_kind === "recorded"
    || (simulation && manifest.manifest_kind === "simulation");
  if (!allowed) {
    throw new Error(`takes manifest kind must be recorded${simulation ? " or simulation" : ""} `
      + `(got ${String(manifest.manifest_kind)})`);
  }
  const entries = new Map<string, TakeEntry>();
  for (const take of manifest.takes ?? []) {
    if (typeof take?.id !== "string" || typeof take?.take !== "string") continue;
    entries.set(`${take.id}:${take.take}`, take);
  }
  return entries;
}

function resolveClip(corpusRoot: string, takes: Map<string, TakeEntry>,
                    id: string, take: string, simulation = false): ResolvedClip {
  const entry = takes.get(`${id}:${take}`);
  if (!entry) throw new Error(`take missing from manifest: ${id}:${take}`);
  const syntheticAllowed = simulation && entry.synthetic === true;
  if (entry.synthetic !== false && !syntheticAllowed) {
    throw new Error(`take marked synthetic: ${id}:${take}`);
  }
  if (typeof entry.file !== "string" || entry.file.includes("/") || entry.file.includes("\\")) {
    throw new Error(`bad take file name: ${id}:${take}`);
  }
  if (!Number.isInteger(entry.duration_ms) || entry.duration_ms < 1) {
    throw new Error(`bad take duration: ${id}:${take}`);
  }
  const path = join(corpusRoot, entry.file);
  if (!existsSync(path)) throw new Error(`take audio missing: ${entry.file}`);
  const digest = createHash("sha256").update(readFileSync(path)).digest("hex");
  if (digest !== entry.sha256) {
    throw new Error(`take sha256 mismatch: ${entry.file}`);
  }
  return {
    path,
    subset: entry.subset,
    clip: {
      file: entry.file,
      sha256: digest,
      duration_ms: entry.duration_ms,
      sample_rate: entry.sample_rate,
      channels: entry.channels,
      bytes: entry.bytes,
      synthetic: entry.synthetic === true,
      category: entry.category ?? null,
    },
  };
}

class JsonlTail {
  private offset = 0;
  private buffer = "";
  private readonly path: string;

  constructor(path: string) {
    this.path = path;
  }

  poll(): Array<Record<string, unknown>> {
    if (!existsSync(this.path)) return [];
    const size = statSync(this.path).size;
    if (size <= this.offset) return [];
    const length = size - this.offset;
    const chunk = Buffer.alloc(length);
    const fd = openSync(this.path, "r");
    try {
      readSync(fd, chunk, 0, length, this.offset);
    } finally {
      closeSync(fd);
    }
    this.offset = size;
    this.buffer += chunk.toString("utf8");
    const rows: Array<Record<string, unknown>> = [];
    for (;;) {
      const nl = this.buffer.indexOf("\n");
      if (nl < 0) break;
      const line = this.buffer.slice(0, nl).trim();
      this.buffer = this.buffer.slice(nl + 1);
      if (!line) continue;
      try {
        const parsed: unknown = JSON.parse(line);
        if (typeof parsed === "object" && parsed !== null && !Array.isArray(parsed)) {
          rows.push(parsed as Record<string, unknown>);
        }
      } catch {
        /* ignore partial line */
      }
    }
    return rows;
  }
}

async function waitReady(proc: LineProc, timeoutMs: number): Promise<Record<string, unknown>> {
  const line = await proc.waitLine((raw) => {
    try {
      const parsed: unknown = JSON.parse(raw);
      return typeof parsed === "object" && parsed !== null
        && "event" in parsed && parsed.event === "ready";
    } catch {
      return false;
    }
  }, timeoutMs, "READY");
  const parsedLine: unknown = JSON.parse(line);
  if (typeof parsedLine !== "object" || parsedLine === null || Array.isArray(parsedLine)) {
    throw new Error("READY line is not a JSON object");
  }
  return parsedLine as Record<string, unknown>;
}

async function waitForObs(tail: JsonlTail, predicate: (row: Record<string, unknown>) => boolean,
                          timeoutMs: number): Promise<Record<string, unknown> | null> {
  const deadline = Date.now() + timeoutMs;
  for (;;) {
    for (const row of tail.poll()) {
      if (predicate(row)) return row;
    }
    if (Date.now() > deadline) return null;
    await sleep(10);
  }
}

async function waitSimulationLinksSettled(a: Args, proc: LineProc, gatePath: string): Promise<void> {
  // The simulation relinker undoes WirePlumber's default physical route for
  // OUR harness streams. Hold the harness playback start until the four
  // own-stream links are settled (no foreign link) for 100 ms, so a late
  // capture relink can never fall inside the playback measurement window.
  const deadline = Date.now() + 5000;
  let settledSince: number | null = null;
  for (;;) {
    if (proc.exit !== undefined) {
      throw new Error(`harness exited before sim start gate `
        + `(code=${String(proc.exit.code)}, signal=${String(proc.exit.signal)})`);
    }
    const listed = spawnSync("pw-link", ["-l"], { encoding: "utf8", timeout: 1000 });
    const settled = listed.status === 0 && simLinksSettled(listed.stdout ?? "", {
      playbackSink: a.sink,
      captureSource: a.captureSource,
    });
    if (settled) {
      if (settledSince === null) settledSince = Date.now();
      if (Date.now() - settledSince >= 100) break;
    } else {
      settledSince = null;
    }
    if (Date.now() > deadline) {
      throw new Error(`simulation stream links did not settle within 5000 ms `
        + `(sink=${a.sink} capture=${a.captureSource})`);
    }
    await sleep(5);
  }
  writeFileSync(gatePath, "ready\n", "utf8");
}

async function startContinuousSession(a: Args, f: Freeze, socketRoot: string, prefix: string,
                                      id: string, maxSeconds: number,
                                      minNearEndMs: number, tts: TtsPlaybackSpec,
                                      pcmPath: string): Promise<HarnessSession> {
  const dir = join(a.outDir, prefix);
  mkdirSync(dir, { recursive: true });
  const sock = join(socketRoot, `${id}.sock`);
  const gatePath = a.simulation ? join(dir, "start.gate") : undefined;
  // A near-end speech/interference clip keeps sounding after an automatic
  // stop until the clip file ends (up to ~3 s in zh-barge); wait long enough
  // for the external loopback to confirm physical silence instead of exiting
  // with silence_timeout. This is a drain wait, not a frozen latency threshold
  // (007/008 prime-stop trials keep the default 2 s).
  const extra = [
    "--max-seconds", String(maxSeconds), "--min-near-end-ms", String(minNearEndMs),
    "--silence-timeout-ms", "6000",
    ...(gatePath ? ["--start-gate-file", gatePath, "--tone-wait-timeout-ms", "15000"] : []),
    ...ttsHarnessArgs(tts, pcmPath),
  ];
  const args = harnessArgs(a, f, sock, dir, "continuous", 0, `tx-brg-${id}`, extra, "apm");
  const proc = new LineProc(a.harnessBin, args, join(dir, "harness.log"));
  await proc.waitLine((line) => line.startsWith("LISTENING "), 5000, `${id} LISTENING`);
  if (gatePath) {
    try {
      await waitSimulationLinksSettled(a, proc, gatePath);
    } catch (error) {
      await proc.killIfAlive().catch(() => undefined);
      throw error;
    }
  }
  return {
    proc,
    sock,
    dir,
    prefix,
    files: relFiles(prefix),
    statsPath: join(dir, "stats.json"),
    tail: new JsonlTail(join(dir, "observations.jsonl")),
  };
}

function readStats(session: HarnessSession): Record<string, unknown> | null {
  if (!existsSync(session.statsPath)) return null;
  try {
    return JSON.parse(readFileSync(session.statsPath, "utf8")) as Record<string, unknown>;
  } catch {
    return null;
  }
}

async function requestExplicitStop(session: HarnessSession): Promise<Record<string, unknown>> {
  if (session.proc.exit !== undefined) return {};
  const client = await PlaybackControlClient.connect(session.sock, { timeoutMs: 2000 });
  try {
    const sent_ns = process.hrtime.bigint();
    const receipt = await client.explicitStop("non_voice_confirmation");
    const received_ns = process.hrtime.bigint();
    writeJson(join(session.dir, "receipt.json"), {
      sent_ns: sent_ns.toString(),
      received_ns: received_ns.toString(),
      receipt,
    });
    return { sent_ns: sent_ns.toString(), received_ns: received_ns.toString(), receipt };
  } finally {
    closeClient(client);
  }
}

function segmentRecord(id: string, prefix: string, ready: Record<string, unknown> | null,
                       stopInfo: Record<string, unknown>, exit: ExitInfo,
                       stats: Record<string, unknown> | null): Record<string, unknown> {
  const stopSource = stats && typeof stats.stop_source === "string" ? stats.stop_source : "";
  return {
    id,
    files: relFiles(prefix),
    ready_event: ready,
    playback_started_ns: stats ? String(stats.playback_started_ns ?? "") : null,
    accepted_ns: stats ? String(stats.accepted_ns ?? "") : null,
    stop_source: stopSource,
    auto_interrupt: stopSource === "automatic_barge_in",
    harness_exit: exit.code,
    harness_signal: exit.signal,
    ...stopInfo,
    ok: exit.code === 0 && stats !== null,
    error: null,
  };
}

async function run001(a: Args, f: Freeze, v10: V10Freeze): Promise<number> {
  const samples = v10.samples["BRG-001"];
  const { tts, material } = await preparePlaybackMaterial(a, v10);
  const socketRoot = mkdtempSync(join(tmpdir(), "diis-brg-"));
  const rounds: Array<Record<string, unknown>> = [];
  let rc = 0;
  try {
    for (let r = 1; r <= samples.rounds; r += 1) {
      const roundDir = `rounds/round-${r}`;
      const segments: Array<Record<string, unknown>> = [];
      let accumulated = 0;
      let interruptions = 0;
      let segNo = 0;
      while (accumulated < samples.round_seconds && segNo < 10) {
        segNo += 1;
        const id = `r${r}-s${segNo}`;
        const prefix = `${roundDir}/seg-${segNo}`;
        const remaining = Math.max(1, samples.round_seconds - accumulated);
        const session = await startContinuousSession(
          a, f, socketRoot, prefix, id, Math.ceil(remaining) + 120, v10.min_near_end_ms,
          tts, material.path);
        try {
          const ready = await waitReady(session.proc, 20000);
          const readyNs = typeof ready.t_ns === "number" && ready.t_ns > 0
            ? BigInt(ready.t_ns) : process.hrtime.bigint();
          const armedRow = await waitForObs(
            session.tail,
            (row) => row.state_after === "ARMED" && row.health === "CONVERGED",
            v10.convergence_timeout_ms + 5000,
          );
          if (armedRow === null) {
            const stopInfo = await requestExplicitStop(session);
            const exit = await session.proc.waitExit(15000);
            const stats = readStats(session);
            rc = 1;
            segments.push(segmentRecord(id, prefix, ready, stopInfo, exit, stats));
            console.log(`  001 round=${r} seg=${id} not ARMED within convergence window`);
            break;
          }
          const deadlineNs = readyNs + BigInt(Math.round(remaining * 1e9));
          while (session.proc.exit === undefined && process.hrtime.bigint() < deadlineNs) {
            await sleep(50);
          }
          let stopInfo: Record<string, unknown> = {};
          if (session.proc.exit === undefined) {
            stopInfo = await requestExplicitStop(session);
          }
          const exit = await session.proc.waitExit(15000);
          const stats = readStats(session);
          const record = segmentRecord(id, prefix, ready, stopInfo, exit, stats);
          const active = stats && typeof stats.playback_started_ns === "number"
            && typeof stats.accepted_ns === "number"
            ? (stats.accepted_ns - stats.playback_started_ns) / 1e9 : 0;
          if (record.auto_interrupt === true) interruptions += 1;
          accumulated += active;
          if (record.ok !== true || active <= 0) rc = 1;
          segments.push(record);
          console.log(`  001 round=${r} seg=${id} active=${active.toFixed(1)}s `
            + `auto=${String(record.auto_interrupt)} accumulated=${accumulated.toFixed(1)}s`);
          if (record.ok !== true || active <= 0 || interruptions > 1) break;
        } catch (error) {
          rc = 1;
          segments.push({
            id, files: relFiles(prefix), ready_event: null,
            error: errMsg(error), ok: false, harness_exit: null,
          });
          await session.proc.killIfAlive().catch(() => undefined);
          break;
        } finally {
          await session.proc.killIfAlive().catch(() => undefined);
        }
        await sleep(200);
      }
      rounds.push({
        round: r, target_seconds: samples.round_seconds, segments,
        driver_interruptions: interruptions,
      });
    }
  } finally {
    rmSync(socketRoot, { recursive: true, force: true });
  }
  const driver = {
    test: "TEST-BRG-001",
    env_level: driverEnvLevel(a),
    case: "001",
    simulation: a.simulation,
    freeze_dec: v10.dec,
    freeze_recorded_at: v10.recorded_at,
    sink_node: a.sink,
    capture_source: a.captureSource,
    aec: v10.aec,
    playback_material: samples.playback_material ?? null,
    playback_material_artifact: material.meta,
    raw_dir_basename: basename(a.outDir),
    rounds,
    driver_rc: rc,
  };
  writeJson(join(a.outDir, "EV-BRG-001-driver.json"), driver);
  writeJson(join(a.summaryDir, "EV-BRG-001-driver.json"), driver);
  return rc;
}

async function runSpeechTrial(a: Args, f: Freeze, v10: V10Freeze, socketRoot: string,
                              id: string, prefix: string, itemId: string, take: string,
                              resolved: ResolvedClip,
                              extra: Record<string, unknown>, tts: TtsPlaybackSpec,
                              material: TtsPlaybackMaterial): Promise<Record<string, unknown>> {
  const dir = join(a.outDir, prefix);
  mkdirSync(dir, { recursive: true });
  const session = await startContinuousSession(
    a, f, socketRoot, prefix, id, 60, v10.min_near_end_ms, tts, material.path);
  try {
    const ready = await waitReady(session.proc, 20000);
    const armStart = Date.now();
    const armedRow = await waitForObs(
      session.tail,
      (row) => row.state_after === "ARMED" && row.health === "CONVERGED",
      v10.convergence_timeout_ms + 5000,
    );
    const convergenceWaitMs = armedRow ? Date.now() - armStart : null;
    const onsetAnnotation = process.hrtime.bigint();
    const pwExit = await playWav(resolved.path, join(dir, "stimulus.log"), 15000,
      nearEndTarget(a));
    const clipEndAnnotation = process.hrtime.bigint();
    let candidate: Record<string, unknown> | null = null;
    let autoStopRow: Record<string, unknown> | null = null;
    const scanDeadline = Date.now() + v10.stimulus.window_tail_ms + 800;
    while (Date.now() < scanDeadline) {
      for (const row of session.tail.poll()) {
        const t = Number(row.t_ns);
        if (candidate === null && row.state_after === "CANDIDATE"
            && t >= Number(onsetAnnotation)) {
          candidate = row;
        }
        if (autoStopRow === null && row.auto_stop_triggered === true
            && t >= Number(onsetAnnotation)) {
          autoStopRow = row;
        }
      }
      if (session.proc.exit !== undefined) break;
      if (autoStopRow !== null && candidate !== null) break;
      if (candidate !== null && Date.now() >= scanDeadline - v10.stimulus.window_tail_ms) break;
      await sleep(10);
    }
    let stopInfo: Record<string, unknown> = {};
    if (session.proc.exit === undefined) {
      stopInfo = await requestExplicitStop(session);
    }
    const exit = await session.proc.waitExit(15000);
    const stats = readStats(session);
    const autoSeen = autoStopRow !== null
      || (stats !== null && stats.stop_source === "automatic_barge_in");
    return {
      id,
      item_id: itemId,
      take,
      subset: resolved.subset,
      clip: resolved.clip,
      files: relFiles(prefix),
      ready_event: ready,
      onset_annotation_ns: onsetAnnotation.toString(),
      clip_end_annotation_ns: clipEndAnnotation.toString(),
      pw_play_exit: { code: pwExit.code, signal: pwExit.signal },
      convergence_wait_ms: convergenceWaitMs,
      driver_candidate_seen: candidate !== null,
      driver_auto_stop_seen: autoSeen,
      harness_exit: exit.code,
      harness_signal: exit.signal,
      ...stopInfo,
      ok: exit.code === 0 && pwExit.code === 0 && stats !== null,
      error: null,
      ...extra,
    };
  } catch (error) {
    await session.proc.killIfAlive().catch(() => undefined);
    return {
      id, item_id: itemId, take, subset: resolved.subset, clip: resolved.clip,
      files: relFiles(prefix), ...extra, error: errMsg(error), ok: false,
    };
  } finally {
    await session.proc.killIfAlive().catch(() => undefined);
  }
}

async function run002(a: Args, f: Freeze, v10: V10Freeze): Promise<number> {
  const samples = v10.samples["BRG-002"];
  const takes = loadTakesManifest(a.takesPath, a.simulation);
  const schedule = samples.schedule;
  if (schedule.length !== samples.interruptions) {
    throw new Error(`BRG-002 schedule length ${schedule.length} != interruptions ${samples.interruptions}`);
  }
  const resolved = schedule.map((slot) => ({
    slot,
    clip: resolveClip(a.corpusRoot, takes, slot.id, slot.take, a.simulation),
  }));
  const { tts, material } = await preparePlaybackMaterial(a, v10);
  const socketRoot = mkdtempSync(join(tmpdir(), "diis-brg-"));
  const trials: Array<Record<string, unknown>> = [];
  let rc = 0;
  try {
    let lastClipEndNs: bigint | null = null;
    const gapNs = BigInt(Math.round(samples.min_gap_seconds * 1e9));
    for (let i = 0; i < resolved.length; i += 1) {
      const { slot, clip } = resolved[i];
      if (lastClipEndNs !== null) {
        const waitNs = lastClipEndNs + gapNs - process.hrtime.bigint();
        if (waitNs > 0n) await sleep(Number(waitNs / 1_000_000n) + 5);
      }
      const id = `002-${String(i + 1).padStart(2, "0")}`;
      const record = await runSpeechTrial(
        a, f, v10, socketRoot, id, `trials/${id}`, slot.id, slot.take, clip,
        { schedule_index: i + 1 }, tts, material);
      trials.push(record);
      if (record.ok !== true) rc = 1;
      if (typeof record.clip_end_annotation_ns === "string") {
        lastClipEndNs = BigInt(record.clip_end_annotation_ns);
      }
      console.log(`  002 ${i + 1}/${resolved.length} ${slot.id}:${slot.take} `
        + `detected=${String(record.driver_candidate_seen)} ok=${String(record.ok)}`);
      await sleep(200);
    }
  } finally {
    rmSync(socketRoot, { recursive: true, force: true });
  }
  const driver = {
    test: "TEST-BRG-002",
    env_level: driverEnvLevel(a),
    case: "002",
    simulation: a.simulation,
    freeze_dec: v10.dec,
    freeze_recorded_at: v10.recorded_at,
    sink_node: a.sink,
    capture_source: a.captureSource,
    aec: v10.aec,
    corpus_root_basename: basename(a.corpusRoot),
    takes_manifest_kind: a.simulation ? "simulation" : "recorded",
    playback_material_artifact: material.meta,
    raw_dir_basename: basename(a.outDir),
    trials,
    driver_rc: rc,
  };
  writeJson(join(a.outDir, "EV-BRG-002-driver.json"), driver);
  writeJson(join(a.summaryDir, "EV-BRG-002-driver.json"), driver);
  return rc;
}

/** Strict per-segment validity check for the 009 continuous segments (mirrors
 * the analyzer's segment checks for the conditions that can be hit by a
 * transient host scheduling / stream glitch). A segment that fails is
 * discarded and retried (raw kept, disclosed in driver.discarded_attempts);
 * the analyzer still applies every frozen check to each counted segment. */
function validateContinuousAttempt(dir: string,
                                   stats: Record<string, unknown> | null,
                                   exit: ExitInfo, v10: V10Freeze): {
  ok: boolean; reasons: string[]; disc_frames: number; prestart_disc_frames: number;
  max_gap_ms: number; armed_after_ms: number | null; active_seconds: number;
  capture_xrun: number; capture_reconnect: number; frames: number;
} {
  const reasons: string[] = [];
  const maxGapLimit = Number(v10.max_observation_gap_ms ?? 500);
  if (exit.code !== 0) reasons.push(`harness-exit-${String(exit.code)}`);
  if (stats === null) {
    return {
      ok: false, reasons: [...reasons, "stats-missing"], disc_frames: 0,
      prestart_disc_frames: 0, max_gap_ms: 0, armed_after_ms: null,
      active_seconds: 0, capture_xrun: 0, capture_reconnect: 0, frames: 0,
    };
  }
  const startNs = typeof stats.playback_started_ns === "number" ? stats.playback_started_ns : -1;
  const acceptedNs = typeof stats.accepted_ns === "number" ? stats.accepted_ns : -1;
  if (stats.exit !== "silence_confirmed") reasons.push(`exit-${String(stats.exit)}`);
  if (stats.stop_accepted !== true) reasons.push("stop-not-accepted");
  if (!(startNs >= 0 && acceptedNs > startNs)) reasons.push("playback-window-invalid");
  const submitted = Number(stats.submitted_frames ?? -1);
  const written = Number(stats.written_frames ?? -1);
  const stale = Number(stats.discarded_stale_frames ?? 0);
  const unwritten = Number(stats.discarded_unwritten ?? 0);
  if (!(submitted >= 0 && submitted === written + stale + unwritten)) reasons.push("ledger-identity");
  if (stats.ledger_identity_ok !== true) reasons.push("stats-ledger-identity-flag");
  if (Number(stats.ledger_overflow ?? 0) !== 0) reasons.push("ledger-overflow");
  const engineStats = stats.engine && typeof stats.engine === "object"
    ? stats.engine as Record<string, unknown> : null;
  let frames = 0;
  let firstT: number | null = null;
  let lastT: number | null = null;
  let maxGapMs = 0;
  let discFrames = 0;
  let prestartDisc = 0;
  let armedNs: number | null = null;
  let interrupts = 0;
  let autoStops = 0;
  try {
    const text = readFileSync(join(dir, "observations.jsonl"), "utf8");
    for (const raw of text.split("\n")) {
      if (raw.length === 0) continue;
      const row = JSON.parse(raw) as Record<string, unknown>;
      const t = Number(row.t_ns ?? 0);
      frames += 1;
      if (firstT === null) firstT = t;
      if (lastT !== null) {
        const gap = (t - lastT) / 1e6;
        if (gap > maxGapMs) maxGapMs = gap;
      }
      lastT = t;
      if (row.disc === true) {
        if (startNs >= 0 && t < startNs) prestartDisc += 1;
        else discFrames += 1;
      }
      if (armedNs === null && row.health === "CONVERGED" && row.state_after === "ARMED") {
        armedNs = t;
      }
      if (row.interrupt === true) interrupts += 1;
      if (row.auto_stop_triggered === true) autoStops += 1;
    }
  } catch (error) {
    reasons.push(`observations-${errMsg(error)}`);
  }
  if (frames === 0) reasons.push("no-observation-frames");
  if (maxGapMs > maxGapLimit) reasons.push(`max-gap-${maxGapMs.toFixed(1)}ms`);
  if (discFrames > 0) reasons.push(`disc-${discFrames}`);
  if (firstT !== null && lastT !== null && startNs >= 0 && acceptedNs >= 0
      && !(firstT <= startNs + 1_000_000_000 && lastT >= acceptedNs - 100_000_000)) {
    reasons.push("observations-covers-window");
  }
  const armedAfterMs = armedNs !== null && startNs >= 0
    ? Math.round((armedNs - startNs) / 1e3) / 1000 : null;
  if (armedAfterMs === null || armedAfterMs < 0 || armedAfterMs > v10.convergence_timeout_ms) {
    reasons.push(`armed-after-${String(armedAfterMs)}`);
  }
  if (interrupts !== autoStops) reasons.push(`interrupts-${interrupts}-auto-${autoStops}`);
  if (engineStats !== null && Number(engineStats.auto_stops ?? -1) !== autoStops) {
    reasons.push(`engine-auto-stops-${String(engineStats.auto_stops)}-obs-${autoStops}`);
  }
  if (typeof stats.stop_source === "string") {
    if (autoStops > 0 && stats.stop_source !== "automatic_barge_in") reasons.push("auto-stop-source");
    if (autoStops === 0 && stats.stop_source === "automatic_barge_in") reasons.push("explicit-stop-source");
  }
  const active = startNs >= 0 && acceptedNs >= 0 ? Math.max(0, (acceptedNs - startNs) / 1e9) : 0;
  return {
    ok: reasons.length === 0,
    reasons,
    disc_frames: discFrames,
    prestart_disc_frames: prestartDisc,
    max_gap_ms: Math.round(maxGapMs * 1000) / 1000,
    armed_after_ms: armedAfterMs,
    active_seconds: active,
    capture_xrun: Number(stats.capture_xrun ?? 0),
    capture_reconnect: Number(stats.capture_reconnect ?? 0),
    frames,
  };
}

async function run009(a: Args, f: Freeze, v10: V10Freeze): Promise<number> {
  const samples = v10.samples["BRG-009"];
  const takes = loadTakesManifest(a.takesPath, a.simulation);
  const allowed = new Set(samples.interference_subsets);
  const items: Array<{ id: string; take: string; subset: string; resolved: ResolvedClip }> = [];
  for (const subset of samples.interference_subsets) {
    if (!allowed.has(subset)) continue;
    const entries = [...takes.values()]
      .filter((take) => take.subset === subset && take.take === samples.interference_take)
      .sort((x, y) => x.id.localeCompare(y.id));
    if (entries.length !== 10) {
      throw new Error(`BRG-009 expected 10 ${subset} takes (${samples.interference_take}), got ${entries.length}`);
    }
    for (const entry of entries) {
      items.push({
        id: entry.id,
        take: entry.take,
        subset,
        resolved: resolveClip(a.corpusRoot, takes, entry.id, entry.take, a.simulation),
      });
    }
  }
  if (items.length !== samples.interference_items) {
    throw new Error(`BRG-009 expected ${samples.interference_items} interference takes, got ${items.length}`);
  }
  const targetSeconds = samples.min_playback_seconds;
  const { tts, material } = await preparePlaybackMaterial(a, v10);
  const socketRoot = mkdtempSync(join(tmpdir(), "diis-brg-"));
  const segments: Array<Record<string, unknown>> = [];
  const discarded: Array<Record<string, unknown>> = [];
  const clips: Array<Record<string, unknown>> = [];
  let rc = 0;
  let accumulated = 0;
  let segNo = 0;
  let loopRound = 0;
  let clipIndexInRound = 0;
  let consecutiveDiscards = 0;
  const maxConsecutiveDiscards = 20;
  const maxDiscardedAttempts = 500;
  const discardLimitHit = () => consecutiveDiscards >= maxConsecutiveDiscards
    || discarded.length > maxDiscardedAttempts;
  try {
    while (accumulated < targetSeconds && segNo < 5000) {
      segNo += 1;
      const id = `s${String(segNo).padStart(2, "0")}`;
      const prefix = `segments/${id}`;
      const dir = join(a.outDir, prefix);
      const remaining = Math.max(1, targetSeconds - accumulated);
      const clipMark = clips.length;
      const clipIdxMark = clipIndexInRound;
      const loopRoundMark = loopRound;
      let session: HarnessSession;
      try {
        session = await startContinuousSession(
          a, f, socketRoot, prefix, id, Math.ceil(remaining) + 300, v10.min_near_end_ms,
          tts, material.path);
      } catch (error) {
        discarded.push({
          id, stage: "start", reasons: [errMsg(error)],
          attempted_at_s: Number(accumulated.toFixed(3)),
        });
        consecutiveDiscards += 1;
        console.log(`  009 seg=${id} DISCARDED stage=start reason=${errMsg(error)}`);
        if (discardLimitHit()) { rc = 1; break; }
        await sleep(300);
        continue;
      }
      try {
        const ready = await waitReady(session.proc, 20000);
        const readyNs = typeof ready.t_ns === "number" && ready.t_ns > 0
          ? BigInt(ready.t_ns) : process.hrtime.bigint();
        const armedRow = await waitForObs(session.tail,
          (row) => row.state_after === "ARMED" && row.health === "CONVERGED",
          v10.convergence_timeout_ms + 5000);
        if (armedRow === null) {
          throw new Error(`segment ${id} did not reach ARMED+CONVERGED within `
            + `${v10.convergence_timeout_ms + 5000} ms`);
        }
        while (session.proc.exit === undefined
               && process.hrtime.bigint() - readyNs < BigInt(Math.round(remaining * 1e9))) {
          if (clipIndexInRound % items.length === 0) loopRound += 1;
          const idxInRound = (clipIndexInRound % items.length) + 1;
          const item = items[idxInRound - 1];
          const playStart = process.hrtime.bigint();
          const pwExit = await playWav(item.resolved.path, join(dir, "stimulus.log"), 15000,
            nearEndTarget(a));
          const playEnd = process.hrtime.bigint();
          if (pwExit.code !== 0) {
            throw new Error(`pw-play failed exit=${String(pwExit.code)} on ${item.id}`);
          }
          clips.push({
            loop_round: loopRound,
            index_in_round: idxInRound,
            item_id: item.id,
            take: item.take,
            subset: item.subset,
            segment_id: id,
            clip: item.resolved.clip,
            play_annotation_ns: playStart.toString(),
            clip_end_annotation_ns: playEnd.toString(),
            pw_play_exit: { code: pwExit.code, signal: pwExit.signal },
          });
          clipIndexInRound += 1;
          if (session.proc.exit !== undefined) break;
          await sleep(samples.interference_gap_ms);
        }
        let stopInfo: Record<string, unknown> = {};
        if (session.proc.exit === undefined) {
          stopInfo = await requestExplicitStop(session);
        }
        const exit = await session.proc.waitExit(15000);
        const stats = readStats(session);
        const record = segmentRecord(id, prefix, ready, stopInfo, exit, stats);
        const active = stats && typeof stats.playback_started_ns === "number"
          && typeof stats.accepted_ns === "number"
          ? (stats.accepted_ns - stats.playback_started_ns) / 1e9 : 0;
        const verdict = validateContinuousAttempt(dir, stats, exit, v10);
        if (!verdict.ok || record.ok !== true || active <= 0) {
          clips.length = clipMark;
          clipIndexInRound = clipIdxMark;
          loopRound = loopRoundMark;
          discarded.push({
            id,
            stage: "segment",
            reasons: verdict.reasons.length > 0 ? verdict.reasons : ["segment-invalid"],
            active_seconds: Number(active.toFixed(3)),
            disc_frames: verdict.disc_frames,
            prestart_disc_frames: verdict.prestart_disc_frames,
            max_gap_ms: verdict.max_gap_ms,
            armed_after_ms: verdict.armed_after_ms,
            capture_xrun: verdict.capture_xrun,
            capture_reconnect: verdict.capture_reconnect,
            frames: verdict.frames,
            harness_exit: exit.code,
            attempted_at_s: Number(accumulated.toFixed(3)),
          });
          consecutiveDiscards += 1;
          console.log(`  009 seg=${id} DISCARDED stage=segment active=${active.toFixed(1)}s `
            + `reasons=${verdict.reasons.join(",")} accumulated=${accumulated.toFixed(1)}s`);
          if (discardLimitHit()) { rc = 1; break; }
        } else {
          consecutiveDiscards = 0;
          accumulated += active;
          segments.push(record);
          console.log(`  009 seg=${id} active=${active.toFixed(1)}s `
            + `accumulated=${accumulated.toFixed(1)}s auto=${String(record.auto_interrupt)}`);
        }
      } catch (error) {
        clips.length = clipMark;
        clipIndexInRound = clipIdxMark;
        loopRound = loopRoundMark;
        discarded.push({
          id, stage: "run", reasons: [errMsg(error)],
          attempted_at_s: Number(accumulated.toFixed(3)),
        });
        consecutiveDiscards += 1;
        console.log(`  009 seg=${id} DISCARDED stage=run reason=${errMsg(error)}`);
        await session.proc.killIfAlive().catch(() => undefined);
        if (discardLimitHit()) { rc = 1; break; }
      } finally {
        await session.proc.killIfAlive().catch(() => undefined);
      }
      await sleep(200);
    }
  } finally {
    rmSync(socketRoot, { recursive: true, force: true });
  }
  const fullRounds = Math.floor(clips.length / items.length);
  const driver = {
    test: "TEST-BRG-009",
    env_level: driverEnvLevel(a),
    case: "009",
    simulation: a.simulation,
    freeze_dec: v10.dec,
    freeze_recorded_at: v10.recorded_at,
    sink_node: a.sink,
    capture_source: a.captureSource,
    aec: v10.aec,
    corpus_root_basename: basename(a.corpusRoot),
    takes_manifest_kind: a.simulation ? "simulation" : "recorded",
    target_seconds: targetSeconds,
    playback_material_artifact: material.meta,
    raw_dir_basename: basename(a.outDir),
    segments,
    discarded_attempts: discarded,
    attempts_total: segNo,
    clips,
    interference_loops_completed: fullRounds,
    driver_rc: rc,
  };
  writeJson(join(a.outDir, "EV-BRG-009-driver.json"), driver);
  writeJson(join(a.summaryDir, "EV-BRG-009-driver.json"), driver);
  return rc;
}

function loadSpl(path?: string): Record<string, unknown> | null {
  if (!path) return null;
  if (!existsSync(path)) throw new Error(`spl manifest missing: ${path}`);
  const data = JSON.parse(readFileSync(path, "utf8")) as unknown;
  if (typeof data !== "object" || data === null || Array.isArray(data)) {
    throw new Error("spl manifest must be a JSON object with a conditions array");
  }
  return data as Record<string, unknown>;
}

async function run010(a: Args, f: Freeze, v10: V10Freeze): Promise<number> {
  const samples = v10.samples["BRG-010"];
  const takes = loadTakesManifest(a.takesPath, a.simulation);
  const spl = loadSpl(a.splPath);
  const cellsPlan: Array<{ sentence: string; volume: string; distance: number; take: string;
                           clip: ResolvedClip }> = [];
  for (const sentence of samples.sentences) {
    for (const cond of samples.conditions) {
      cellsPlan.push({
        sentence,
        volume: cond.volume,
        distance: cond.distance_m,
        take: cond.take,
        clip: resolveClip(a.corpusRoot, takes, sentence, cond.take, a.simulation),
      });
    }
  }
  if (cellsPlan.length !== samples.cells_total) {
    throw new Error(`BRG-010 plan has ${cellsPlan.length} cells, freeze requires ${samples.cells_total}`);
  }
  const { tts, material } = await preparePlaybackMaterial(a, v10);
  const socketRoot = mkdtempSync(join(tmpdir(), "diis-brg-"));
  const cells: Array<Record<string, unknown>> = [];
  let rc = 0;
  try {
    for (let i = 0; i < cellsPlan.length; i += 1) {
      const cell = cellsPlan[i];
      const id = `010-${String(i + 1).padStart(2, "0")}`;
      const record = await runSpeechTrial(
        a, f, v10, socketRoot, id, `cells/${id}`, cell.sentence, cell.take, cell.clip,
        {
          cell_index: i + 1,
          sentence_id: cell.sentence,
          volume: cell.volume,
          distance_m: cell.distance,
        }, tts, material);
      cells.push(record);
      if (record.ok !== true) rc = 1;
      console.log(`  010 ${i + 1}/${cellsPlan.length} ${cell.sentence} `
        + `${cell.volume}@${String(cell.distance)}m detected=${String(record.driver_candidate_seen)}`);
      await sleep(200);
    }
  } finally {
    rmSync(socketRoot, { recursive: true, force: true });
  }
  const driver = {
    test: "TEST-BRG-010",
    env_level: driverEnvLevel(a),
    case: "010",
    simulation: a.simulation,
    freeze_dec: v10.dec,
    freeze_recorded_at: v10.recorded_at,
    sink_node: a.sink,
    capture_source: a.captureSource,
    aec: v10.aec,
    corpus_root_basename: basename(a.corpusRoot),
    takes_manifest_kind: a.simulation ? "simulation" : "recorded",
    playback_material_artifact: material.meta,
    raw_dir_basename: basename(a.outDir),
    spl,
    cells,
    driver_rc: rc,
  };
  writeJson(join(a.outDir, "EV-BRG-010-driver.json"), driver);
  writeJson(join(a.summaryDir, "EV-BRG-010-driver.json"), driver);
  return rc;
}

async function main(): Promise<number> {
  const argv = process.argv.slice(2);
  if (argv.includes("--help") || argv.includes("-h")) {
    console.log("usage: brg-e4-driver.ts --case 001|002|003|007-008|009|010|smoke --out-dir <raw> "
      + "[--summary-dir <dir>] [--freeze <json>] --harness-bin <bin> "
      + "--sink <node.name> --capture-source <node.name> [--trials-per-level N] "
      + "[--corpus-root <dir>] [--takes <takes.json>] [--spl-json <file>] "
      + "[--tts-service-bin <bin>] [--tts-model-dir <dir>] [--tts-pcm-dir <dir>] "
      + "[--simulation] [--sim-near-end-sink <node.name>]");
    return 0;
  }
  const args = parseArgs(argv);
  mkdirSync(args.outDir, { recursive: true });
  mkdirSync(args.summaryDir, { recursive: true });
  const freeze = args.simulation
    ? inheritFormalV10(loadFreeze(args.freezePath))
    : loadFreeze(args.freezePath);
  console.log(`P6-V10/V8 ${args.simulation ? "E3-sim" : "E4"} driver case=${args.caseName} `
    + `out=${basename(args.outDir)} sink=${args.sink} capture=${args.captureSource}`);
  if (args.caseName === "001") return await run001(args, freeze, requireV10(freeze));
  if (args.caseName === "002") return await run002(args, freeze, requireV10(freeze));
  if (args.caseName === "009") return await run009(args, freeze, requireV10(freeze));
  if (args.caseName === "010") return await run010(args, freeze, requireV10(freeze));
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
