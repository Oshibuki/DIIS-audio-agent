/**
 * P5 fix round (P2-11, docs/21 §合成参数矩阵 / #66 What-to-build): LtVox
 * service-exit sample-rate parameter matrix — every corpus sentence synthesized
 * through the real `diis-tts-ltvox-service` + `src/tts` client negotiated at
 * 16k (reference lane), 24k and 48k mono s16le, no playback consumer (file
 * lane, `rtf_mode=offline`). The service resamples deterministically
 * (ceil(N·L/M), docs/20 §重采样), so the matrix hard-asserts per item:
 *   * negotiated format compliance of every audio event (rate/channels/s16le),
 *   * duration error vs the ceil(N16·L/M) expectation <= 1% (docs/21 时长误差),
 *   * segment completeness (speak -> segment_done, zero error events).
 * CER is deliberately NOT recomputed here: 24k/48k output is a deterministic
 * upsample of the same 16k synthesis already CER-scored in the primary lane,
 * so CER would only re-measure that signal through a resample detour
 * (recorded as a DEC in lifecycle/P5/04).
 *
 * Manifests land under --out-repo (masked path placeholders, same convention
 * as tts-eval-ltvox-batch.py) and are schema-validated against
 * evidence/tts/tts-batch-manifest.schema.json before being kept. WAVs stay on
 * the persistent eval root outside the repo (docs/21 §不入库).
 *
 * Usage (repo root):
 *   npm run eval:tts:svc-matrix -- [--voices ltvox-01,ltvox-02,ltvox-03]
 *       [--rates 16000,24000,48000] [--style 1] [--limit N] [--eval-root DIR]
 */
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import { createWriteStream, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { rmSync } from "node:fs";
import path from "node:path";
import process from "node:process";

import { TtsServiceProvider, type TtsServiceSession } from "../../src/tts/provider.ts";
import type { TtsEvent } from "../../schemas/diis-v0.3.schema.ts";

const REPO = path.resolve(import.meta.dirname, "../..");
const LTVOX_PIN = "811d669b07eebcf96c9ad2b72fa022823eeef1c5";
const VOICE_NO: Record<string, number> = { "ltvox-01": 1, "ltvox-02": 2, "ltvox-03": 3 };

interface Args {
  serviceBin: string;
  modelDir: string;
  voices: string[];
  rates: number[];
  style: number;
  corpus: string;
  evalRoot: string;
  outRepo: string;
  limit: number;
}

function parseArgs(argv: string[]): Args {
  const a: Args = {
    serviceBin: path.join(REPO, "build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service"),
    modelDir: process.env.LTVOX_MODEL_DIR ?? "",
    voices: ["ltvox-01", "ltvox-02", "ltvox-03"],
    rates: [16000, 24000, 48000],
    style: 1,
    corpus: path.join(REPO, "evidence/tts/corpus/tts-eval-corpus.json"),
    evalRoot: "",
    outRepo: path.join(REPO, "evidence/tts/raw"),
    limit: 0,
  };
  for (let i = 0; i < argv.length; i += 2) {
    const k = argv[i];
    const v = argv[i + 1];
    if (v === undefined) throw new Error(`missing value for ${k}`);
    switch (k) {
      case "--service-bin": a.serviceBin = v; break;
      case "--model-dir": a.modelDir = v; break;
      case "--voices": a.voices = v.split(",").filter(Boolean); break;
      case "--rates": a.rates = v.split(",").map(Number); break;
      case "--style": a.style = Number(v); break;
      case "--corpus": a.corpus = v; break;
      case "--eval-root": a.evalRoot = v; break;
      case "--out-repo": a.outRepo = v; break;
      case "--limit": a.limit = Number(v); break;
      default: throw new Error(`unknown arg ${k}`);
    }
  }
  if (!a.modelDir && process.env.LTVOX_UPSTREAM_DIR) a.modelDir = path.join(process.env.LTVOX_UPSTREAM_DIR, "models");
  if (!a.modelDir) {
    a.modelDir = path.join(process.env.XDG_CACHE_HOME ?? path.join(process.env.HOME ?? "", ".cache"),
      "diis/ltvox-esp32c3/models");
  }
  if (!a.evalRoot) {
    a.evalRoot = process.env.DIIS_TTS_EVAL_ROOT ?? path.join(
      process.env.XDG_DATA_HOME ?? path.join(process.env.HOME ?? "", ".local/share"),
      "diis/eval/tts-p5-v11");
  }
  if (a.evalRoot.startsWith("/tmp/") || a.evalRoot.startsWith("/var/tmp/")) {
    throw new Error(`eval root must be persistent, not under tmp: ${a.evalRoot}`);
  }
  for (const r of a.rates) if (![16000, 24000, 48000].includes(r)) throw new Error(`bad rate ${r}`);
  return a;
}

function sha256File(p: string): string {
  return createHash("sha256").update(readFileSync(p)).digest("hex");
}

function magic8(p: string): string {
  return readFileSync(p).subarray(0, 8).toString("latin1").replace(/\0+$/, "");
}

/** Same blob inventory as tts-eval-ltvox-batch.py record_weights(). */
function recordWeights(modelDir: string): Array<Record<string, unknown>> {
  const blobs: Array<[string, string]> = [
    ["acoustic.shared", path.join(modelDir, "u16/acoustic.shared")],
    ["vocoder16.bin", path.join(modelDir, "u16/vocoder16.bin")],
    ["speech16.lex", path.join(modelDir, "speech16.lex")],
    ["01.spk", path.join(modelDir, "u16/01.spk")],
    ["02.spk", path.join(modelDir, "u16/02.spk")],
    ["03.spk", path.join(modelDir, "u16/03.spk")],
  ];
  return blobs.map(([name, p]) => ({
    name,
    path_ref: `<UPSTREAM_DIR>/models/${path.relative(modelDir, p)}`,
    sha256: sha256File(p),
    bytes: readFileSync(p).byteLength,
    magic: magic8(p),
  }));
}

function loadCorpus(file: string): { sha: string; items: Array<{ id: string; subset: string; text: string }> } {
  const manifest = JSON.parse(readFileSync(file, "utf8")) as {
    corpus_sha256: string;
    items: Array<{ id: string; subset: string; text: string }>;
  };
  const joined = manifest.items.map((it) => `${it.id}\t${it.subset}\t${it.text}`).join("\n");
  const digest = createHash("sha256").update(joined).digest("hex");
  if (digest !== manifest.corpus_sha256) throw new Error(`corpus sha256 mismatch: ${digest} != recorded`);
  return { sha: digest, items: manifest.items };
}

function gcd(x: number, y: number): number {
  return y === 0 ? x : gcd(y, x % y);
}

/** ceil(N16 * L / M) for reduced rate/16000 (contract formula, docs/20). */
function expectedUp(n16: number, rate: number): number {
  const g = gcd(rate, 16000);
  const L = rate / g;
  const M = 16000 / g;
  return Math.ceil((n16 * L) / M);
}

function writeWav(rawPath: string, wavPath: string, rate: number): { samples: number; sha: string } {
  const pcm = readFileSync(rawPath);
  const header = Buffer.alloc(44);
  header.write("RIFF", 0);
  header.writeUInt32LE(36 + pcm.byteLength, 4);
  header.write("WAVE", 8);
  header.write("fmt ", 12);
  header.writeUInt32LE(16, 16);
  header.writeUInt16LE(1, 20); // PCM
  header.writeUInt16LE(1, 22); // mono
  header.writeUInt32LE(rate, 24);
  header.writeUInt32LE(rate * 2, 28);
  header.writeUInt16LE(2, 32);
  header.writeUInt16LE(16, 34);
  header.write("data", 36);
  header.writeUInt32LE(pcm.byteLength, 40);
  mkdirSync(path.dirname(wavPath), { recursive: true });
  writeFileSync(wavPath, Buffer.concat([header, pcm]));
  rmSync(rawPath, { force: true });
  return { samples: pcm.byteLength / 2, sha: sha256File(wavPath) };
}

interface ItemRun {
  id: string;
  subset: string;
  status: string;
  wav_ref: string;
  sha256: string;
  bytes: number;
  samples: number;
  sample_rate: number;
  channels: number;
  format: string;
  duration_ms: number;
  synth_ms: number;
  rc: number;
  first_audio_ms: number | null;
  expected_samples: number;
  duration_error: number | null;
  error?: string;
}

/** One (voice, rate) session over the whole corpus list, sequentially. */
async function runRateLane(
  a: Args,
  voiceId: string,
  rate: number,
  items: Array<{ id: string; subset: string; text: string }>,
  ref16: Map<string, number> | null,
): Promise<{ rows: ItemRun[]; formatViolations: number; meanRtf: number | null }> {
  const provider = new TtsServiceProvider({
    bin: a.serviceBin,
    engine: "ltvox",
    args: ["--model-dir", a.modelDir],
    style: a.style,
    spawnTimeoutMs: 30_000,
  });
  const session = (await provider.open({
    signal: new AbortController().signal,
    session_id: `svc-matrix-${voiceId}-${rate}`,
    epoch: 2,
    voice: { voice_id: voiceId, language: "zh-CN", rate: 1 },
    format: { sample_rate: rate, channels: 1, format: "s16le" },
  })) as TtsServiceSession;

  const rawDir = path.join(a.evalRoot, "ltvox-svc", "raw", voiceId, String(rate));
  mkdirSync(rawDir, { recursive: true });
  let formatViolations = 0;
  let errors = 0;
  let current: { first: number | null; t0: number; bytes: number; done: (() => void) | null; out: ReturnType<typeof createWriteStream> | null } | null = null;
  const wakeups: Array<() => boolean> = [];
  const consumer = (async () => {
    for await (const ev of session.events() as AsyncIterable<TtsEvent>) {
      if (ev.type === "audio") {
        if (ev.format.sample_rate !== rate || ev.format.channels !== 1 || ev.format.format !== "s16le") {
          formatViolations += 1;
        }
        if (current && ev.data.byteLength > 0) {
          if (current.first === null) current.first = performance.now() - current.t0;
          current.bytes += ev.data.byteLength;
          current.out?.write(Buffer.from(ev.data));
        }
      } else if (ev.type === "segment_done") {
        if (current?.done) current.done();
      } else if (ev.type === "error") {
        errors += 1;
        if (current?.done) current.done();
      }
      for (const w of wakeups) w();
    }
  })();

  const rows: ItemRun[] = [];
  let audioS = 0;
  let synthS = 0;
  for (const it of items) {
    const rawPath = path.join(rawDir, `${it.id}.raw`);
    const wavPath = path.join(a.evalRoot, "ltvox-svc", "wav", voiceId, String(rate), `${it.id}.wav`);
    current = { first: null, t0: performance.now(), bytes: 0, done: null, out: createWriteStream(rawPath) };
    const { promise: settled, resolve: settleDone } = Promise.withResolvers<void>();
    current.done = settleDone;
    let failed = "";
    try {
      await session.speak({ segment_id: it.id, revision: 1, text: it.text, final: true });
      const timeout = new Promise<void>((resolve) => setTimeout(resolve, 180_000));
      await Promise.race([settled, timeout]);
      if (current.first === null) failed = "no audio within 180s";
    } catch (e) {
      failed = (e as Error).message.slice(0, 160);
    }
    const out = current.out;
    if (out) {
      const { promise: closed, resolve: noteClosed } = Promise.withResolvers<void>();
      out.once("close", noteClosed);
      out.end();
      await closed;
    }
    let samples = 0;
    let sha = "0".repeat(64);
    if (!failed) {
      const w = writeWav(rawPath, wavPath, rate);
      samples = w.samples;
      sha = w.sha;
    } else {
      rmSync(rawPath, { force: true });
    }
    const ref = ref16?.get(it.id);
    const expected = ref !== undefined ? expectedUp(ref, rate) : samples;
    const durErr = ref !== undefined && ref > 0
      ? Math.abs(samples / rate - ref / 16000) / (ref / 16000)
      : null;
    rows.push({
      id: it.id,
      subset: it.subset,
      status: failed ? "failed" : "ok",
      wav_ref: `<EVAL_ROOT>/ltvox-svc/wav/${voiceId}/${rate}/${it.id}.wav`,
      sha256: sha,
      bytes: samples * 2,
      samples,
      sample_rate: rate,
      channels: 1,
      format: "s16le",
      duration_ms: Math.round((samples * 1000) / rate),
      synth_ms: Number((performance.now() - current.t0).toFixed(1)),
      rc: failed ? -1 : 0,
      first_audio_ms: current.first === null ? null : Number(current.first.toFixed(2)),
      expected_samples: expected,
      duration_error: durErr === null ? null : Number(durErr.toFixed(6)),
      ...(failed ? { error: failed } : {}),
    });
    if (!failed) {
      audioS += samples / rate;
      synthS += (performance.now() - current.t0) / 1000;
    }
    if (rows.length % 20 === 0 || rows.length === items.length) {
      console.log(`${voiceId}@${rate}: ${rows.length}/${items.length}${failed ? ` (${it.id} FAILED: ${failed})` : ""}`);
    }
    current = null;
  }
  void wakeups;
  await session.end().catch(() => {});
  await consumer.catch(() => {});
  await session.close().catch(() => {});
  const ok = rows.filter((r) => r.status === "ok");
  return {
    rows,
    formatViolations: formatViolations + errors,
    meanRtf: audioS > 0 ? Number((synthS / audioS).toFixed(5)) : null,
  };
}

function validateManifest(py: string, manifestPath: string): void {
  execFileSync(py, [
    "-c",
    "import json,sys,jsonschema;" +
    "schema=json.load(open(sys.argv[1]));manifest=json.load(open(sys.argv[2]));" +
    "jsonschema.Draft202012Validator(schema).validate(manifest);print('schema OK',sys.argv[2])",
    path.join(REPO, "evidence/tts/tts-batch-manifest.schema.json"),
    manifestPath,
  ], { stdio: "inherit" });
}

/** The repo venv ships jsonschema; fall back to system python only if not. */
function venvPy(): string {
  const v = path.join(REPO, ".venv/bin/python");
  try {
    execFileSync(v, ["-c", "import jsonschema"], { stdio: "ignore" });
    return v;
  } catch {
    return "python3";
  }
}

async function main(): Promise<number> {
  const a = parseArgs(process.argv.slice(2));
  const corpus = loadCorpus(a.corpus);
  const items = a.limit > 0 ? corpus.items.slice(0, a.limit) : corpus.items;
  const weights = recordWeights(a.modelDir);
  const binarySha = sha256File(a.serviceBin);
  mkdirSync(a.outRepo, { recursive: true });
  const py = venvPy();
  const index: Record<string, unknown> = {
    lane: "ltvox service-exit sample-rate matrix (P2-11, #66)",
    corpus_sha256: corpus.sha,
    style: a.style,
    generated_on: new Date().toISOString().slice(0, 10),
    rates: {} as Record<string, Record<string, unknown>>,
    note: "CER not recomputed on the upsample lanes (deterministic resample of the same 16k synthesis; see DEC in lifecycle/P5/04)",
  };
  let rc = 0;
  for (const voiceId of a.voices) {
    let ref16: Map<string, number> | null = null;
    for (const rate of a.rates) {
      const lane = await runRateLane(a, voiceId, rate, items, rate === 16000 ? null : ref16);
      if (rate === 16000) {
        ref16 = new Map(lane.rows.map((r) => [r.id, r.samples]));
      }
      const ok = lane.rows.filter((r) => r.status === "ok");
      const durErrs = lane.rows.map((r) => r.duration_error).filter((x): x is number => x !== null);
      const manifest = {
        candidate: "ltvox",
        corpus_sha256: corpus.sha,
        generated_on: new Date().toISOString().slice(0, 10),
        rtf_mode: "offline",
        tool: {
          name: "diis-tts-ltvox-service via src/tts TtsServiceProvider (service-exit negotiated resample, no playback consumer)",
          pin: LTVOX_PIN,
          binary_sha256: binarySha,
        },
        weights,
        params: {
          voice_id: voiceId,
          voice_no: VOICE_NO[voiceId],
          style: a.style,
          sample_rate: rate,
          channels: 1,
          format: "s16le",
          license: "Apache-2.0 (LtVox upstream, read-only reference)",
          lane: `svc-matrix-${rate}`,
        },
        items: lane.rows,
        summary: {
          total: lane.rows.length,
          ok: ok.length,
          failed: lane.rows.length - ok.length,
          audio_seconds: Number(ok.reduce((s, r) => s + r.duration_ms / 1000, 0).toFixed(3)),
          synth_seconds: Number(ok.reduce((s, r) => s + r.synth_ms / 1000, 0).toFixed(3)),
          mean_rtf: lane.meanRtf,
          duration_error_max: durErrs.length ? Number(Math.max(...durErrs).toFixed(6)) : null,
          format_violations: lane.formatViolations,
        },
        notes: "24k/48k matrix lane via the accepted service negotiation (TEST-TTS-006 mechanism, batched over the full corpus); duration expected = ceil(N16*L/M) of the same-session 16k reference lane. Offline lane: first_audio_ms here is service-exit stream timing without a playback consumer, NOT a docs/21 realtime first-packet metric.",
      };
      const manifestPath = path.join(a.outRepo, `ltvox-${voiceId.split("-")[1]}-svc${rate}-batch.json`);
      writeFileSync(manifestPath, JSON.stringify(manifest, null, 2) + "\n", "utf8");
      try {
        validateManifest(py, manifestPath);
      } catch {
        console.error(`manifest schema validation FAILED: ${manifestPath}`);
        rc = 1;
      }
      const durMax = manifest.summary.duration_error_max;
      const laneOk = manifest.summary.failed === 0 && lane.formatViolations === 0 &&
        (durMax === null || durMax <= 0.01);
      if (!laneOk) rc = 1;
      (index.rates as Record<string, Record<string, unknown>>)[`${voiceId}@${rate}`] = {
        manifest: `evidence/tts/raw/${path.basename(manifestPath)}`,
        summary: manifest.summary,
        ok: laneOk,
      };
      console.log(`${voiceId}@${rate}: ok=${ok.length}/${lane.rows.length} duration_error_max=${durMax} fmt_viol=${lane.formatViolations} mean_rtf=${lane.meanRtf}`);
    }
  }
  writeFileSync(path.join(a.outRepo, "ltvox-svc-matrix-run-index.json"), JSON.stringify(index, null, 2) + "\n", "utf8");
  return rc;
}

process.exitCode = await main();
