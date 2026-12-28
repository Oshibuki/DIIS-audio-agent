#!/usr/bin/env node
/**
 * P6 software-simulation zh-barge corpus generator (DEC-P6-013, E3 only).
 *
 * Generates the E3 simulation corpus on the persistent disk under
 *   ${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim/
 * (never /tmp, never committed audio):
 *   * base 40 takes: barge-true (20) real ltvox TTS via src/tts
 *     TtsServiceProvider (diis-tts-ltvox-service, engine=ltvox, 48 kHz mono
 *     s16le); barge-nonvoice (10) + barge-bg (10) deterministic synthetic
 *     signals (cough/keyboard/cup_clink/door/background_voice/tv);
 *   * 002 extra 30 takes: barge-true take02 (20) + take03 (01..10), simulation
 *     copies of the take01 PCM (no distinct human re-recording exists in E3);
 *   * 010 60 condition takes: 10 sentences x 6 conditions (low/medium/high x
 *     0.5 m/2.0 m), deterministic dB scaling of the take01 PCM (-12/-6/0 dB
 *     volume, 0/-6 dB distance); writes 010-spl-sim.json with the
 *     simulation-equivalent dB SPL mapping (not a sound-level-meter reading).
 *
 * Writes takes.json (manifest_kind=simulation) carrying simulation=true,
 * evidence_level=E3, formal_e4=false, tts_synthesis_allowed=true (actual),
 * generator version, seed and parameters. Verify with
 *   zh-barge-verify.py --simulation --takes <root>/takes.json --audio-root <root>
 * The formal human-recorded corpus rules are untouched: a simulation manifest
 * is rejected without --simulation and is never E4 evidence.
 */
import { createHash } from "node:crypto";
import { mkdirSync, readFileSync, renameSync, writeFileSync } from "node:fs";
import { homedir } from "node:os";
import { basename, join, resolve } from "node:path";
import process from "node:process";
import { pathToFileURL } from "node:url";

import {
  defaultTtsModelDir, preflightTtsPlaybackPaths, synthesizeTtsTexts,
  type TtsPlaybackArgs,
} from "./brg-e4-tts.ts";

export const DEFAULT_SIM_SEED = 20261227;
export const SIM_GENERATOR_VERSION = "1.0.0";
export const SIM_GENERATOR_NAME = "scripts/acceptance/zh-barge-sim-gen.ts";
export const SIM_ROOT_CONVENTION = "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim";
export const DEFAULT_TTS_SERVICE_BIN = "build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service";
export const SIM_SAMPLE_RATE = 48000;

export interface ChecklistItem {
  id: string;
  subset: string;
  category: string;
  text: string | null;
  cue: string | null;
}

export interface Checklist {
  corpus_sha256?: string;
  items: ChecklistItem[];
}

export interface SimulationPlanItem {
  item: ChecklistItem;
  source: "ltvox_tts" | "deterministic_signal";
}

export interface SimulationMetaTts {
  voiceId: string;
  style: number;
  sampleRate: number;
}

export function defaultSimCorpusRoot(env: Record<string, string | undefined> = process.env): string {
  const base = env.XDG_DATA_HOME && env.XDG_DATA_HOME.length > 0
    ? env.XDG_DATA_HOME
    : join(homedir(), ".local", "share");
  return join(base, "diis", "corpus", "zh-barge-sim");
}

export function assertPersistentSimRoot(root: string, tmpDir: string | undefined = undefined): string {
  const resolved = resolve(root);
  const tmpRoots = ["/tmp", "/var/tmp"];
  if (tmpDir) tmpRoots.push(resolve(tmpDir));
  for (const temp of tmpRoots) {
    if (resolved === temp || resolved.startsWith(`${temp}/`)) {
      throw new Error(`simulation corpus root must not be under a temporary directory: ${resolved}`);
    }
  }
  return resolved;
}

export function planSimulationItems(checklist: Checklist): SimulationPlanItem[] {
  const items = checklist.items ?? [];
  if (items.length !== 40) throw new Error(`checklist must contain 40 items, got ${items.length}`);
  const plan = items.map((item): SimulationPlanItem => ({
    item,
    source: item.subset === "barge-true" ? "ltvox_tts" : "deterministic_signal",
  }));
  const trueCount = plan.filter((p) => p.source === "ltvox_tts").length;
  const nonvoice = plan.filter((p) => p.item.subset === "barge-nonvoice").length;
  const bg = plan.filter((p) => p.item.subset === "barge-bg").length;
  if (trueCount !== 20 || nonvoice !== 10 || bg !== 10) {
    throw new Error(`expected 20/10/10 barge-true/nonvoice/bg, got ${trueCount}/${nonvoice}/${bg}`);
  }
  return plan;
}

export function simTakeFile(item: { id: string; subset: string }, take = "take01"): string {
  const number = item.id.slice(item.id.lastIndexOf("-") + 1);
  return `${item.subset}-${number}-${take}.wav`;
}

export const SIM_010_SENTENCES = [
  "barge-true-01", "barge-true-03", "barge-true-05", "barge-true-08", "barge-true-10",
  "barge-true-12", "barge-true-13", "barge-true-15", "barge-true-17", "barge-true-20",
];

export interface Sim010Condition {
  volume: "low" | "medium" | "high";
  distance_m: number;
  take: string;
  gain_db: number;
  spl_db: number;
}

export const SIM_010_CONDITIONS: Sim010Condition[] = [
  { volume: "low", distance_m: 0.5, take: "low-0p5", gain_db: -12, spl_db: 52 },
  { volume: "low", distance_m: 2, take: "low-2", gain_db: -18, spl_db: 46 },
  { volume: "medium", distance_m: 0.5, take: "med-0p5", gain_db: -6, spl_db: 58 },
  { volume: "medium", distance_m: 2, take: "med-2", gain_db: -12, spl_db: 52 },
  { volume: "high", distance_m: 0.5, take: "high-0p5", gain_db: 0, spl_db: 64 },
  { volume: "high", distance_m: 2, take: "high-2", gain_db: -6, spl_db: 58 },
];

export interface SimExtraTakePlan {
  kind: "002" | "010";
  id: string;
  subset: "barge-true";
  take: string;
  gain_db: number;
  volume: "low" | "medium" | "high" | "n/a";
  distance_m: number | null;
}

/** Extra simulation takes for the frozen 002 schedule and 010 matrix (DEC-P6-014). */
export function planExtraSimulationTakes(): SimExtraTakePlan[] {
  const trueIds = Array.from({ length: 20 }, (_, i) => `barge-true-${String(i + 1).padStart(2, "0")}`);
  const out: SimExtraTakePlan[] = [];
  for (const id of trueIds) {
    out.push({
      kind: "002", id, subset: "barge-true", take: "take02",
      gain_db: 0, volume: "n/a", distance_m: null,
    });
  }
  for (const id of trueIds.slice(0, 10)) {
    out.push({
      kind: "002", id, subset: "barge-true", take: "take03",
      gain_db: 0, volume: "n/a", distance_m: null,
    });
  }
  for (const id of SIM_010_SENTENCES) {
    for (const cond of SIM_010_CONDITIONS) {
      out.push({
        kind: "010", id, subset: "barge-true", take: cond.take,
        gain_db: cond.gain_db, volume: cond.volume, distance_m: cond.distance_m,
      });
    }
  }
  return out;
}

/** Deterministic s16le gain scaling used for the 010 simulation condition takes. */
export function scalePcmS16(pcm: Buffer, gainDb: number): Buffer {
  if (gainDb === 0) return Buffer.from(pcm);
  if (pcm.byteLength % 2 !== 0) throw new Error("s16le PCM must be even-length");
  const factor = 10 ** (gainDb / 20);
  const out = Buffer.alloc(pcm.byteLength);
  for (let i = 0; i < pcm.byteLength; i += 2) {
    const value = Math.round(pcm.readInt16LE(i) * factor);
    out.writeInt16LE(Math.max(-32768, Math.min(32767, value)), i);
  }
  return out;
}

/** Simulation-equivalent 6-condition dB SPL manifest (not a meter measurement). */
export function sim010SplManifest(): Record<string, unknown> {
  return {
    schema: "diis.brg-e4-sim-spl.v1",
    dec: "DEC-P6-014",
    simulation: true,
    evidence_level: "E3-sim",
    formal_e4: false,
    note: "Simulation-equivalent dB SPL derived from the synthetic near-end condition gain "
      + "(reference high@0.5m = 64.0 dB SPL; low/medium/high = -12/-6/0 dB; "
      + "2.0m vs 0.5m = -6 dB). NOT a sound-level-meter measurement.",
    conditions: SIM_010_CONDITIONS.map((cond) => ({
      volume: cond.volume,
      distance_m: cond.distance_m,
      spl_db: cond.spl_db,
      gain_db: cond.gain_db,
    })),
  };
}

export function encodeWavS16leMono(pcm: Buffer, sampleRate: number): Buffer {
  if (pcm.byteLength % 2 !== 0) throw new Error("s16le PCM must be even-length");
  const header = Buffer.alloc(44);
  header.write("RIFF", 0, "ascii");
  header.writeUInt32LE(36 + pcm.byteLength, 4);
  header.write("WAVE", 8, "ascii");
  header.write("fmt ", 12, "ascii");
  header.writeUInt32LE(16, 16);
  header.writeUInt16LE(1, 20);
  header.writeUInt16LE(1, 22);
  header.writeUInt32LE(sampleRate, 24);
  header.writeUInt32LE(sampleRate * 2, 28);
  header.writeUInt16LE(2, 32);
  header.writeUInt16LE(16, 34);
  header.write("data", 36, "ascii");
  header.writeUInt32LE(pcm.byteLength, 40);
  return Buffer.concat([header, pcm]);
}

export function padPcmMono(
  pcm: Buffer,
  sampleRate: number,
  opts: { leadMs: number; tailMs: number; minDurationMs: number },
): Buffer {
  const evenPcm = pcm.byteLength % 2 === 0 ? pcm : pcm.subarray(0, pcm.byteLength - 1);
  const srcFrames = evenPcm.byteLength / 2;
  const leadFrames = Math.round((sampleRate * Math.max(0, opts.leadMs)) / 1000);
  const tailFrames = Math.round((sampleRate * Math.max(0, opts.tailMs)) / 1000);
  const minFrames = Math.round((sampleRate * Math.max(0, opts.minDurationMs)) / 1000);
  let totalFrames = Math.max(srcFrames + leadFrames + tailFrames, minFrames);
  // Keep whole-millisecond boundaries so JS Math.round and the Python
  // validator's round() agree exactly on duration_ms (no half-even mismatch).
  if (sampleRate % 1000 === 0) {
    const framesPerMs = sampleRate / 1000;
    totalFrames = Math.ceil(totalFrames / framesPerMs) * framesPerMs;
  }
  const out = Buffer.alloc(totalFrames * 2);
  evenPcm.copy(out, leadFrames * 2);
  return out;
}

class Rng {
  private state: number;

  constructor(seed: number) {
    this.state = (seed >>> 0) || 0x9e3779b9;
  }

  nextU32(): number {
    let x = this.state;
    x ^= x << 13;
    x >>>= 0;
    x ^= x >>> 17;
    x ^= x << 5;
    x >>>= 0;
    this.state = x;
    return x;
  }

  next(): number {
    return this.nextU32() / 4294967296;
  }

  range(min: number, max: number): number {
    return min + (max - min) * this.next();
  }
}

function rngForItem(item: ChecklistItem, seed: number): Rng {
  const digest = createHash("sha256").update(`${seed}:${item.id}`).digest();
  return new Rng(digest.readUInt32LE(0));
}

function clampSample(value: number): number {
  if (!Number.isFinite(value)) return 0;
  const scaled = Math.round(value * 32767);
  return Math.max(-32768, Math.min(32767, scaled));
}

function floatToPcm(samples: Float64Array): Buffer {
  const out = Buffer.alloc(samples.length * 2);
  for (let i = 0; i < samples.length; i += 1) {
    out.writeInt16LE(clampSample(samples[i]), i * 2);
  }
  return out;
}

/** Deterministic E3 synthetic interference/background signal (never human audio). */
export function syntheticSignalPcm(
  item: ChecklistItem,
  seed: number,
  sampleRate = SIM_SAMPLE_RATE,
): Buffer {
  const rng = rngForItem(item, seed);
  const category = item.category;
  let durationMs: number;
  switch (category) {
    case "cough": durationMs = rng.range(600, 1200); break;
    case "keyboard": durationMs = rng.range(800, 1300); break;
    case "cup_clink": durationMs = rng.range(500, 900); break;
    case "door": durationMs = rng.range(800, 1300); break;
    case "background_voice": durationMs = rng.range(2200, 3000); break;
    case "tv": durationMs = rng.range(2200, 3000); break;
    default: durationMs = rng.range(600, 1200); break;
  }
  const frames = Math.max(1, Math.round((sampleRate * durationMs) / 1000));
  const out = new Float64Array(frames);

  const addBurst = (
    startMs: number, lengthMs: number, amp: number, decayTauMs: number,
    generator: (localIndex: number) => number,
  ): void => {
    const start = Math.round((sampleRate * startMs) / 1000);
    const length = Math.round((sampleRate * lengthMs) / 1000);
    const tau = Math.max(1, (sampleRate * decayTauMs) / 1000);
    for (let i = 0; i < length; i += 1) {
      const at = start + i;
      if (at >= frames) break;
      const env = Math.exp(-i / tau);
      out[at] += amp * env * generator(i);
    }
  };

  if (category === "cough") {
    const bursts = 2 + Math.floor(rng.next() * 2);
    let cursorMs = rng.range(20, 80);
    let prev = 0;
    for (let b = 0; b < bursts; b += 1) {
      const lengthMs = rng.range(120, 260);
      const amp = rng.range(0.22, 0.35);
      addBurst(cursorMs, lengthMs, amp, rng.range(25, 60), () => {
        const noise = rng.next() * 2 - 1;
        prev = 0.7 * prev + 0.3 * noise;
        return prev * 1.4;
      });
      cursorMs += lengthMs + rng.range(40, 120);
    }
  } else if (category === "keyboard") {
    const clicks = 8 + Math.floor(rng.next() * 9);
    let cursorMs = rng.range(20, 80);
    for (let c = 0; c < clicks; c += 1) {
      const lengthMs = rng.range(4, 11);
      const amp = rng.range(0.12, 0.28);
      addBurst(cursorMs, lengthMs, amp, rng.range(1.5, 4), () => rng.next() * 2 - 1);
      cursorMs += rng.range(50, 160);
      if (cursorMs > durationMs - 40) break;
    }
  } else if (category === "cup_clink") {
    const hits = 2 + Math.floor(rng.next() * 2);
    let cursorMs = rng.range(30, 90);
    for (let h = 0; h < hits; h += 1) {
      const lengthMs = rng.range(260, 480);
      const freq = rng.range(1800, 4200);
      const amp = rng.range(0.14, 0.26);
      const tauMs = rng.range(40, 110);
      addBurst(cursorMs, lengthMs, amp, tauMs, (i) => (
        Math.sin((2 * Math.PI * freq * i) / sampleRate)
        + 0.35 * Math.sin((2 * Math.PI * freq * 1.62 * i) / sampleRate)
      ));
      cursorMs += rng.range(150, 260);
    }
  } else if (category === "door") {
    const thumpFreq = rng.range(70, 140);
    addBurst(rng.range(10, 40), 420, rng.range(0.26, 0.38), rng.range(120, 260),
      (i) => Math.sin((2 * Math.PI * thumpFreq * i) / sampleRate));
    const creakStart = rng.range(180, 260);
    const creakLength = rng.range(450, 700);
    const start = Math.round((sampleRate * creakStart) / 1000);
    const length = Math.round((sampleRate * creakLength) / 1000);
    let phase = 0;
    for (let i = 0; i < length; i += 1) {
      const at = start + i;
      if (at >= frames) break;
      const t = i / Math.max(1, length);
      const freq = 280 + 260 * t;
      phase += (2 * Math.PI * freq) / sampleRate;
      out[at] += 0.07 * Math.sin(t * Math.PI) * Math.sin(phase);
    }
  } else if (category === "background_voice") {
    let lowpass = 0;
    const tones = [rng.range(180, 280), rng.range(300, 420), rng.range(430, 560)];
    const am = [rng.range(2, 5), rng.range(1.5, 4), rng.range(2.5, 6)];
    for (let i = 0; i < frames; i += 1) {
      const t = i / sampleRate;
      const noise = rng.next() * 2 - 1;
      lowpass = 0.92 * lowpass + 0.08 * noise;
      let value = 0.075 * lowpass;
      for (let k = 0; k < tones.length; k += 1) {
        const env = 0.55 + 0.45 * Math.sin(2 * Math.PI * am[k] * t + k);
        value += 0.024 * env * Math.sin(2 * Math.PI * tones[k] * t + k * 1.7);
      }
      out[i] += value;
    }
  } else if (category === "tv") {
    let lowpass = 0;
    const toneA = rng.range(260, 380);
    const toneB = rng.range(520, 880);
    const chimeAt = rng.range(600, 1200);
    for (let i = 0; i < frames; i += 1) {
      const t = i / sampleRate;
      const noise = rng.next() * 2 - 1;
      lowpass = 0.9 * lowpass + 0.1 * noise;
      let value = 0.06 * lowpass;
      value += 0.03 * Math.sin(2 * Math.PI * toneA * t) * (0.5 + 0.5 * Math.sin(2 * Math.PI * 3.1 * t));
      value += 0.02 * Math.sin(2 * Math.PI * toneB * t) * (0.5 + 0.5 * Math.sin(2 * Math.PI * 1.3 * t));
      const dt = (i / sampleRate) * 1000 - chimeAt;
      if (dt >= 0 && dt < 350) {
        value += 0.05 * Math.exp(-dt / 90) * Math.sin(2 * Math.PI * 1200 * (dt / 1000));
      }
      out[i] += value;
    }
  } else {
    for (let i = 0; i < frames; i += 1) out[i] = 0.08 * Math.sin((2 * Math.PI * 440 * i) / sampleRate);
  }
  return floatToPcm(out);
}

export function buildSimulationMeta(input: {
  seed: number;
  generatedOn: string;
  tts: SimulationMetaTts;
  generatorVersion?: string;
}): Record<string, unknown> {
  const version = input.generatorVersion ?? SIM_GENERATOR_VERSION;
  return {
    simulation: true,
    evidence_level: "E3",
    formal_e4: false,
    tts_synthesis_allowed: true,
    tts_engine: "ltvox",
    tts_voice_id: input.tts.voiceId,
    tts_style: input.tts.style,
    tts_sample_rate: input.tts.sampleRate,
    generator: { name: SIM_GENERATOR_NAME, version },
    seed: input.seed,
    generated_on: input.generatedOn,
    root_convention: SIM_ROOT_CONVENTION,
    notes: "E3 software-simulation corpus (DEC-P6-013); barge-true = real ltvox TTS, "
      + "barge-nonvoice/barge-bg = deterministic synthetic signals; never human-recorded, never E4",
    params: {
      wav_format: `s16le mono ${input.tts.sampleRate}`,
      barge_true: {
        source: "ltvox_tts",
        engine: "ltvox",
        provider: "diis-tts-ltvox-service via src/tts TtsServiceProvider (real engine, fake excluded)",
        voice_id: input.tts.voiceId,
        style: input.tts.style,
        sample_rate: input.tts.sampleRate,
        pad_lead_ms: 100,
        pad_tail_ms: 100,
        min_duration_ms: 400,
      },
      barge_nonvoice: {
        source: "deterministic_signal",
        methods: {
          cough: "decaying band-limited noise bursts",
          keyboard: "short decaying click bursts",
          cup_clink: "damped dual-tone clinks",
          door: "low thump + gliding creak",
        },
        pad_lead_ms: 50,
        pad_tail_ms: 100,
        min_duration_ms: 500,
      },
      barge_bg: {
        source: "deterministic_signal",
        methods: {
          background_voice: "low-pass noise + amplitude-modulated formant tones (low level)",
          tv: "low-pass noise + tones + chime burst (low level)",
        },
        pad_lead_ms: 100,
        pad_tail_ms: 100,
        min_duration_ms: 2000,
      },
      extra_takes: {
        dec: "DEC-P6-014",
        barge_true_take02: "copy of take01 PCM for barge-true-01..20 (simulation; no distinct human take)",
        barge_true_take03: "copy of take01 PCM for barge-true-01..10 (simulation; no distinct human take)",
        conditions_010: "deterministic dB scaling of take01 PCM; low/medium/high = -12/-6/0 dB, 0.5m/2.0m = 0/-6 dB",
        spl_equivalence: "010-spl-sim.json (simulation-equivalent dB SPL; not sound-level-meter measured)",
      },
    },
  };
}

interface GenArgs {
  outRoot: string;
  manifestPath: string;
  ttsServiceBin: string;
  ttsModelDir: string;
  seed: number;
  voiceId: string;
  style: number;
  sampleRate: number;
}

function parseArgs(argv: string[]): GenArgs {
  const args: GenArgs = {
    outRoot: defaultSimCorpusRoot(process.env),
    manifestPath: "evidence/p6/corpus/zh-barge.json",
    ttsServiceBin: process.env.DIIS_TTS_SERVICE_BIN ?? DEFAULT_TTS_SERVICE_BIN,
    ttsModelDir: defaultTtsModelDir(),
    seed: DEFAULT_SIM_SEED,
    voiceId: "ltvox-01",
    style: 1,
    sampleRate: SIM_SAMPLE_RATE,
  };
  const needsValue = new Set([
    "--out-root", "--manifest", "--tts-service-bin", "--tts-model-dir", "--seed",
    "--voice", "--style", "--sample-rate",
  ]);
  for (let i = 0; i < argv.length; i += 1) {
    const key = argv[i];
    if (key === "--help" || key === "-h") {
      console.log("usage: zh-barge-sim-gen.ts [--out-root DIR] [--manifest zh-barge.json] "
        + "[--tts-service-bin BIN] [--tts-model-dir DIR] [--seed N] [--voice ltvox-01] "
        + "[--style 0..3] [--sample-rate 48000]");
      process.exit(0);
    }
    if (!needsValue.has(key)) throw new Error(`unknown arg ${key}`);
    const value = argv[i + 1];
    if (value === undefined) throw new Error(`missing value for ${key}`);
    i += 1;
    if (key === "--out-root") args.outRoot = value;
    else if (key === "--manifest") args.manifestPath = value;
    else if (key === "--tts-service-bin") args.ttsServiceBin = value;
    else if (key === "--tts-model-dir") args.ttsModelDir = value;
    else if (key === "--seed") args.seed = Number.parseInt(value, 10);
    else if (key === "--voice") args.voiceId = value;
    else if (key === "--style") args.style = Number.parseInt(value, 10);
    else if (key === "--sample-rate") args.sampleRate = Number.parseInt(value, 10);
  }
  if (!Number.isInteger(args.seed)) throw new Error("--seed must be an integer");
  if (!Number.isInteger(args.style) || args.style < 0 || args.style > 3) {
    throw new Error("--style must be 0..3");
  }
  if (args.sampleRate !== SIM_SAMPLE_RATE) {
    throw new Error(`--sample-rate must be ${SIM_SAMPLE_RATE} (ltvox simulation corpus contract)`);
  }
  return args;
}

function writeFileAtomic(path: string, data: Buffer | string): void {
  const tmp = `${path}.tmp-${process.pid}`;
  writeFileSync(tmp, data);
  renameSync(tmp, path);
}

async function main(): Promise<number> {
  const args = parseArgs(process.argv.slice(2));
  const outRoot = assertPersistentSimRoot(args.outRoot);
  const checklist = JSON.parse(readFileSync(args.manifestPath, "utf8")) as Checklist;
  const plan = planSimulationItems(checklist);
  const generatedOn = new Date().toISOString().slice(0, 10);
  const recordedOn = new Date().toISOString();

  mkdirSync(outRoot, { recursive: true, mode: 0o700 });
  const ttsArgs: TtsPlaybackArgs = {
    ttsServiceBin: args.ttsServiceBin,
    ttsModelDir: args.ttsModelDir,
    ttsPcmDir: outRoot,
  };
  preflightTtsPlaybackPaths(ttsArgs);

  const trueItems = plan.filter((p) => p.source === "ltvox_tts").map((p) => p.item);
  console.log(`[zh-barge-sim] synthesising ${trueItems.length} barge-true items with real ltvox TTS`
    + ` (voice=${args.voiceId} style=${args.style} 48 kHz mono)`);
  const { segments, serviceBinBasename } = await synthesizeTtsTexts(ttsArgs, {
    voice_id: args.voiceId,
    style: args.style,
    texts: trueItems.map((item) => item.text ?? ""),
    sessionId: "zh-barge-sim",
    segmentPrefix: "sim-true",
  });
  if (segments.length !== trueItems.length) {
    throw new Error(`TTS segments ${segments.length} != barge-true items ${trueItems.length}`);
  }

  const capture = {
    recorded_on: recordedOn,
    operator: "software-simulation",
    room: "digital-null-sink-loopback",
    microphone: "diis-sim-mic null-sink monitor",
    placement: "simulated near-end injection (linear digital loopback, no room acoustics)",
    distance_m: null,
    volume: "n/a",
  };

  const takes: Array<Record<string, unknown>> = [];
  const pcmById = new Map<string, Buffer>();
  trueItems.forEach((item, index) => {
    pcmById.set(item.id, padPcmMono(segments[index], args.sampleRate, {
      leadMs: 100, tailMs: 100, minDurationMs: 400,
    }));
  });
  for (const { item } of plan.filter((p) => p.source === "deterministic_signal")) {
    const raw = syntheticSignalPcm(item, args.seed, args.sampleRate);
    const isBg = item.subset === "barge-bg";
    pcmById.set(item.id, padPcmMono(raw, args.sampleRate, {
      leadMs: isBg ? 100 : 50, tailMs: 100, minDurationMs: isBg ? 2000 : 500,
    }));
  }

  const counts: Record<string, number> = { "barge-true": 0, "barge-nonvoice": 0, "barge-bg": 0 };
  for (const { item } of plan) {
    const pcm = pcmById.get(item.id);
    if (!pcm) throw new Error(`missing generated PCM for ${item.id}`);
    const file = simTakeFile(item, "take01");
    const wav = encodeWavS16leMono(pcm, args.sampleRate);
    const target = join(outRoot, file);
    writeFileAtomic(target, wav);
    const frames = pcm.byteLength / 2;
    takes.push({
      id: item.id,
      subset: item.subset,
      category: item.category,
      text: item.text,
      cue: item.cue,
      take: "take01",
      file,
      duration_ms: Math.round((frames * 1000) / args.sampleRate),
      sha256: createHash("sha256").update(wav).digest("hex"),
      bytes: wav.byteLength,
      sample_rate: args.sampleRate,
      channels: 1,
      format: "s16le",
      synthetic: true,
      capture,
    });
    counts[item.subset] = (counts[item.subset] ?? 0) + 1;
  }
  const itemById = new Map(plan.map(({ item }) => [item.id, item]));
  for (const spec of planExtraSimulationTakes()) {
    const item = itemById.get(spec.id);
    const basePcm = pcmById.get(spec.id);
    if (!item || !basePcm) throw new Error(`missing base take for extra ${spec.id}:${spec.take}`);
    const pcm = scalePcmS16(basePcm, spec.gain_db);
    const file = simTakeFile(item, spec.take);
    const wav = encodeWavS16leMono(pcm, args.sampleRate);
    writeFileAtomic(join(outRoot, file), wav);
    takes.push({
      id: item.id,
      subset: item.subset,
      category: item.category,
      text: item.text,
      cue: item.cue,
      take: spec.take,
      file,
      duration_ms: Math.round(((pcm.byteLength / 2) * 1000) / args.sampleRate),
      sha256: createHash("sha256").update(wav).digest("hex"),
      bytes: wav.byteLength,
      sample_rate: args.sampleRate,
      channels: 1,
      format: "s16le",
      synthetic: true,
      capture: spec.kind === "010"
        ? { ...capture, distance_m: spec.distance_m, volume: spec.volume }
        : capture,
    });
    counts[item.subset] = (counts[item.subset] ?? 0) + 1;
  }

  const simulation = buildSimulationMeta({
    seed: args.seed,
    generatedOn,
    tts: { voiceId: args.voiceId, style: args.style, sampleRate: args.sampleRate },
  });
  const manifest = {
    $schema_ref: "https://diis.invalid/schemas/0.3/zh-barge/zh-barge-takes.schema.json",
    version: 1,
    generated_on: generatedOn,
    spec_ref: "docs/23-BARGE-IN-TEST-SPECIFICATION.md#zh-barge-语料规范",
    manifest_kind: "simulation",
    corpus_sha256: checklist.corpus_sha256 ?? "",
    capture_session: {
      recorded_on: recordedOn,
      operator: "software-simulation",
      room: "digital-null-sink-loopback",
      microphone: "diis-sim-mic null-sink monitor",
      placement: "simulated near-end injection (linear digital loopback, no room acoustics)",
      playback_sink: "diis-sim-playback",
      capture_source: "diis-sim-mic.monitor",
      distances_m: [0.0, 0.5, 2.0],
      volume_levels: ["n/a", "low", "medium", "high"],
      batch_id: `zh-barge-sim-${generatedOn}`,
      notes: "E3 software-simulation corpus (DEC-P6-013); not human-recorded, not E4",
    },
    simulation,
    takes,
    summary: { total: takes.length, per_subset: counts, synthetic: true },
  };
  writeFileAtomic(join(outRoot, "takes.json"), `${JSON.stringify(manifest, null, 2)}\n`);
  writeFileAtomic(join(outRoot, "010-spl-sim.json"),
    `${JSON.stringify(sim010SplManifest(), null, 2)}\n`);
  console.log(`[zh-barge-sim] wrote ${takes.length} takes to ${outRoot} `
    + `(tts=${trueItems.length}, service=${basename(serviceBinBasename)}, `
    + `seed=${args.seed}, version=${SIM_GENERATOR_VERSION})`);
  console.log(`[zh-barge-sim] verify: .venv/bin/python scripts/acceptance/zh-barge-verify.py `
    + `--simulation --takes "${join(outRoot, "takes.json")}" --audio-root "${outRoot}"`);
  return 0;
}

const invokedPath = process.argv[1] ? pathToFileURL(process.argv[1]).href : "";
if (import.meta.url === invokedPath) {
  main().then(
    (code) => { process.exitCode = code; },
    (error: unknown) => {
      console.error(error instanceof Error ? error.message : String(error));
      process.exitCode = 1;
    },
  );
}
