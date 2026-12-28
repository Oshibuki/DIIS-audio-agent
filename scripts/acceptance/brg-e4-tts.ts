/**
 * DEC-P6-010: E4 barge-in playback material = real TTS synthesis (LtVox via
 * the P5 `src/tts/` provider), negotiated as 48 kHz mono s16le PCM, written to
 * a persistent (never committed) directory and looped by the native harness
 * `--pcm`. The text manifest is frozen in `evidence/p6/brg-e4-freeze.json`
 * (`v10.tts_playback`); this module only turns that manifest into PCM and
 * never synthesises the near-end stimulus (zh-barge stays real human audio).
 */
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, readFileSync, renameSync, writeFileSync } from "node:fs";
import { homedir } from "node:os";
import { basename, join } from "node:path";
import process from "node:process";

import type { TtsEvent } from "../../schemas/diis-v0.3.schema.ts";
import {
  isUnderTmp,
  nodePathFS,
  resolvePortablePath,
  type PathFS,
  type PathResolverEnv,
} from "../../src/config/paths.ts";
import { resolveServiceBin } from "../../src/tts/config.ts";
import { TtsServiceProvider } from "../../src/tts/provider.ts";

export interface TtsPlaybackFormat {
  sample_rate: number;
  channels: number;
  format: string;
}

export interface TtsPlaybackText {
  id: string;
  text: string;
}

export interface TtsPlaybackSpec {
  dec: string;
  recorded_at?: string;
  recorded_before_formal_data?: boolean;
  source: string;
  engine: string;
  provider?: string;
  format: TtsPlaybackFormat;
  voice_id: string;
  style: number;
  text_manifest: TtsPlaybackText[];
  manifest_sha256?: string;
  sentence_gap_ms: number;
  loop: boolean;
  ready_metric: string;
  ready_baseline_frames: number;
  ready_delta_db: number;
  ready_hold_frames: number;
  silence_metric: string;
  silence_delta_db: number;
  silence_hold_frames: number;
}

export interface TtsPlaybackArgs {
  ttsServiceBin: string;
  ttsModelDir: string;
  ttsPcmDir: string;
}

export interface TtsPlaybackMaterial {
  path: string;
  meta: Record<string, unknown>;
}

const PCM_FORMAT = { sample_rate: 48000, channels: 1, format: "s16le" } as const;
const DEFAULT_SERVICE_BIN = "build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service";

export function defaultTtsPcmDir(): string {
  const base = process.env.XDG_DATA_HOME && process.env.XDG_DATA_HOME.length > 0
    ? process.env.XDG_DATA_HOME
    : join(homedir(), ".local", "share");
  return join(base, "diis", "corpus", "brg-playback-tts");
}

export function defaultTtsModelDir(): string {
  if (process.env.LTVOX_MODEL_DIR) return process.env.LTVOX_MODEL_DIR;
  const cacheBase = process.env.XDG_CACHE_HOME && process.env.XDG_CACHE_HOME.length > 0
    ? process.env.XDG_CACHE_HOME
    : join(homedir(), ".cache");
  return join(cacheBase, "diis", "ltvox-esp32c3", "models");
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === "object" && value !== null && !Array.isArray(value);
}

/** Validates the frozen `v10.tts_playback` block before any synthesis. */
export function validateTtsPlaybackSpec(raw: unknown): TtsPlaybackSpec {
  if (!isRecord(raw)) throw new Error("freeze is missing v10.tts_playback (DEC-P6-010)");
  const spec = raw as unknown as TtsPlaybackSpec;
  if (spec.source !== "tts" || spec.engine !== "ltvox") {
    throw new Error("v10.tts_playback must be real TTS (source=tts, engine=ltvox)");
  }
  if (!spec.recorded_before_formal_data) {
    throw new Error("v10.tts_playback must be frozen before formal data (recorded_before_formal_data=false)");
  }
  const fmt = spec.format;
  if (!isRecord(fmt) || fmt.sample_rate !== PCM_FORMAT.sample_rate ||
      fmt.channels !== PCM_FORMAT.channels || fmt.format !== PCM_FORMAT.format) {
    throw new Error("v10.tts_playback.format must be 48000 mono s16le");
  }
  if (typeof spec.voice_id !== "string" || spec.voice_id.length === 0) {
    throw new Error("v10.tts_playback.voice_id required");
  }
  if (!Number.isInteger(spec.style) || spec.style < 0 || spec.style > 3) {
    throw new Error("v10.tts_playback.style must be an integer 0..3");
  }
  if (!Array.isArray(spec.text_manifest) || spec.text_manifest.length === 0) {
    throw new Error("v10.tts_playback.text_manifest must be a non-empty registered list");
  }
  for (const item of spec.text_manifest) {
    if (!isRecord(item) || typeof item.id !== "string" || item.id.length === 0 ||
        typeof item.text !== "string" || item.text.length === 0) {
      throw new Error("v10.tts_playback.text_manifest entries need id + text");
    }
  }
  if (!Number.isInteger(spec.sentence_gap_ms) || spec.sentence_gap_ms < 0 || spec.sentence_gap_ms > 2000) {
    throw new Error("v10.tts_playback.sentence_gap_ms must be 0..2000");
  }
  if (spec.loop !== true) throw new Error("v10.tts_playback.loop must be true for continuous rounds");
  if (spec.ready_metric !== "broadband_rms" || spec.silence_metric !== "broadband_rms") {
    throw new Error("v10.tts_playback ready/silence metric must be broadband_rms");
  }
  if (!(spec.ready_baseline_frames > 0) || !(spec.ready_hold_frames > 0) ||
      !(spec.ready_delta_db > 0) || !(spec.silence_delta_db > 0)) {
    throw new Error("v10.tts_playback rms criterion values must be positive");
  }
  return spec;
}

/** Stable manifest digest (also the persistent PCM cache key). */
export function ttsManifestSha256(spec: TtsPlaybackSpec): string {
  const canonical = {
    version: "brg-e4-tts-pcm-v1",
    engine: spec.engine,
    voice_id: spec.voice_id,
    style: spec.style,
    format: [spec.format.sample_rate, spec.format.channels, spec.format.format],
    sentence_gap_ms: spec.sentence_gap_ms,
    text_manifest: spec.text_manifest.map((item) => [item.id, item.text]),
  };
  return createHash("sha256").update(JSON.stringify(canonical), "utf8").digest("hex");
}

/** Concatenates per-segment PCM with a fixed silence gap between sentences. */
export function concatTtsSegments(segments: Uint8Array[], gapBytes: number): Buffer {
  if (segments.length === 0) throw new Error("TTS synthesis produced no segments");
  const gap = Math.max(0, Math.round(gapBytes));
  if (gap % 2 !== 0) throw new Error("gapBytes must be s16le-aligned (even)");
  for (const segment of segments) {
    if (segment.byteLength === 0) throw new Error("TTS segment produced no PCM");
    if (segment.byteLength % 2 !== 0) throw new Error("TTS PCM chunk must be s16le-aligned (even)");
  }
  const totalBytes = segments.reduce((sum, s) => sum + s.byteLength, 0) +
    gap * Math.max(0, segments.length - 1);
  const out = Buffer.alloc(totalBytes);
  let offset = 0;
  for (let i = 0; i < segments.length; i += 1) {
    if (i > 0 && gap > 0) {
      out.fill(0, offset, offset + gap);
      offset += gap;
    }
    const chunk = Buffer.from(segments[i].buffer, segments[i].byteOffset, segments[i].byteLength);
    chunk.copy(out, offset);
    offset += chunk.byteLength;
  }
  return out;
}

function errMsg(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

function sha256Bytes(bytes: Uint8Array): string {
  return createHash("sha256").update(bytes).digest("hex");
}

export interface TtsPlaybackPaths {
  serviceBin: string;
  modelDir: string;
}

/**
 * Preflight before `synthesizeTtsPcm`. Shares the provider's exact portable
 * path rules (`src/config/paths.ts` via `resolveServiceBin` and
 * `resolvePortablePath`): `~`/`${HOME}`/`${DIIS_ROOT}` expand, relative model
 * dirs resolve against `DIIS_ROOT`, hardcoded user homes and `/tmp` model paths
 * are refused, and a missing binary/model dir fails before spawning. The
 * service binary keeps plain relative paths resolving against the process cwd,
 * matching `resolveServiceBin`.
 */
export function preflightTtsPlaybackPaths(
  args: TtsPlaybackArgs,
  env: Record<string, string | undefined> = process.env,
  fs: PathFS = nodePathFS(),
): TtsPlaybackPaths {
  const serviceBin = resolveServiceBin({ bin: args.ttsServiceBin }, env);
  if (!serviceBin || !fs.exists(serviceBin)) {
    throw new Error(`TTS service binary missing: ${serviceBin || "<empty>"} ` +
      "(build DIIS_BUILD_MODEL_SERVICES=ON DIIS_BUILD_LTVOX_TTS=ON, or pass --tts-service-bin)");
  }
  if (isUnderTmp(serviceBin)) {
    throw new Error(`TTS service binary under /tmp forbidden: ${serviceBin}`);
  }
  const pathEnv: PathResolverEnv = { HOME: env.HOME ?? homedir() };
  if (env.DIIS_ROOT) pathEnv.DIIS_ROOT = env.DIIS_ROOT;
  const model = resolvePortablePath({
    raw: args.ttsModelDir,
    baseDir: env.DIIS_ROOT,
    mustExist: true,
    forbidTmp: true,
    env: pathEnv,
    fs,
  });
  if (!model.ok || model.path === undefined) {
    throw new Error(`LtVox model dir invalid: ${model.error ?? "unresolved"} ` +
      "(set LTVOX_MODEL_DIR or pass --tts-model-dir; portable ~/${HOME}/${DIIS_ROOT}, not a hardcoded home or /tmp)");
  }
  return { serviceBin, modelDir: model.path };
}

export interface TtsTextSynthesisOptions {
  voice_id: string;
  style: number;
  texts: string[];
  sessionId?: string;
  segmentPrefix?: string;
}

export interface TtsTextSynthesisResult {
  segments: Buffer[];
  serviceBinBasename: string;
}

/**
 * Synthesises a list of texts with the real ltvox service (48 kHz mono s16le),
 * returning one PCM buffer per text in input order. Used by the frozen E4
 * playback material and by the E3 simulation corpus generator (DEC-P6-013);
 * never by the human-recorded zh-barge path.
 */
export async function synthesizeTtsTexts(
  args: TtsPlaybackArgs,
  options: TtsTextSynthesisOptions,
): Promise<TtsTextSynthesisResult> {
  preflightTtsPlaybackPaths(args);
  if (options.texts.length === 0) throw new Error("TTS synthesis needs at least one text");
  const sessionId = options.sessionId ?? "brg-playback-tts";
  const prefix = options.segmentPrefix ?? "brg-pb";
  const provider = new TtsServiceProvider({
    bin: args.ttsServiceBin,
    modelDir: args.ttsModelDir,
    engine: "ltvox",
    style: options.style,
    spawnTimeoutMs: 30_000,
  });
  const session = await provider.open({
    signal: new AbortController().signal,
    session_id: sessionId,
    epoch: 1,
    voice: { voice_id: options.voice_id, language: "zh-CN", rate: 1 },
    format: { ...PCM_FORMAT },
  });
  const segmentIds = options.texts.map((_, i) => `${prefix}-${String(i + 1).padStart(3, "0")}`);
  const chunksBySegment = new Map<string, Buffer[]>();
  const doneSegments = new Set<string>();
  const errors: string[] = [];
  const consumer = (async () => {
    try {
      for await (const ev of session.events()) {
        if (ev.type === "audio") {
          const audio = ev as Extract<TtsEvent, { type: "audio" }>;
          if (audio.format.sample_rate !== PCM_FORMAT.sample_rate ||
              audio.format.channels !== PCM_FORMAT.channels ||
              audio.format.format !== PCM_FORMAT.format) {
            errors.push(`unexpected audio format ${audio.format.sample_rate}/${audio.format.channels}/${audio.format.format}`);
          }
          if (audio.data.byteLength % 2 !== 0) errors.push("odd-length s16le TTS chunk");
          chunksBySegment.get(ev.segment_id)?.push(Buffer.from(audio.data));
        } else if (ev.type === "segment_done") {
          doneSegments.add(ev.segment_id);
        } else if (ev.type === "error") {
          errors.push(`${ev.error.code}: ${ev.error.message}`);
        }
      }
    } catch (error) {
      errors.push(errMsg(error));
    }
  })();
  const waitFor = async (pred: () => boolean, timeoutMs: number, label: string): Promise<void> => {
    const deadline = Date.now() + timeoutMs;
    while (!pred()) {
      if (Date.now() > deadline) throw new Error(`timeout waiting for ${label}`);
      await new Promise<void>((resolveWait) => { setTimeout(resolveWait, 20); });
    }
  };
  try {
    for (let i = 0; i < options.texts.length; i += 1) {
      const segmentId = segmentIds[i];
      chunksBySegment.set(segmentId, []);
      await session.speak({
        segment_id: segmentId, revision: 1, text: options.texts[i], final: true,
      });
      await waitFor(() => doneSegments.has(segmentId) || errors.length > 0, 180_000,
        `TTS segment ${segmentId}`);
      if (errors.length > 0) throw new Error(errors.join("; "));
    }
    await session.end();
    await consumer;
    if (errors.length > 0) throw new Error(errors.join("; "));
    const segments = segmentIds.map((id) => {
      const chunks = chunksBySegment.get(id) ?? [];
      if (chunks.length === 0) throw new Error(`TTS segment ${id} produced no PCM`);
      return Buffer.concat(chunks);
    });
    return { segments, serviceBinBasename: basename(args.ttsServiceBin) };
  } finally {
    await session.close().catch(() => {});
  }
}

async function synthesizeTtsPcm(
  args: TtsPlaybackArgs,
  spec: TtsPlaybackSpec,
): Promise<{ bytes: Buffer; serviceBinBasename: string }> {
  const { segments, serviceBinBasename } = await synthesizeTtsTexts(args, {
    voice_id: spec.voice_id,
    style: spec.style,
    texts: spec.text_manifest.map((item) => item.text),
  });
  const gapBytes = Math.round((PCM_FORMAT.sample_rate * 2 * spec.sentence_gap_ms) / 1000);
  const bytes = concatTtsSegments(segments, gapBytes);
  return { bytes, serviceBinBasename };
}

/** Synthesises (or reuses the cached) persistent TTS playback PCM for a run. */
export async function ensureTtsPlaybackPcm(
  args: TtsPlaybackArgs,
  spec: TtsPlaybackSpec,
): Promise<TtsPlaybackMaterial> {
  validateTtsPlaybackSpec(spec);
  const manifestSha = ttsManifestSha256(spec);
  if (spec.manifest_sha256 && spec.manifest_sha256 !== manifestSha) {
    throw new Error("v10.tts_playback.manifest_sha256 does not match the text manifest");
  }
  const pcmDir = args.ttsPcmDir || defaultTtsPcmDir();
  mkdirSync(pcmDir, { recursive: true, mode: 0o700 });
  const stem = `playback-${manifestSha.slice(0, 16)}-${spec.voice_id}-s${spec.style}`;
  const pcmPath = join(pcmDir, `${stem}.pcm`);
  const metaPath = join(pcmDir, `${stem}.json`);
  if (existsSync(pcmPath) && existsSync(metaPath)) {
    try {
      const cached = JSON.parse(readFileSync(metaPath, "utf8")) as Record<string, unknown>;
      const bytes = readFileSync(pcmPath);
      if (cached.manifest_sha256 === manifestSha && cached.bytes === bytes.byteLength &&
          cached.sha256 === sha256Bytes(bytes)) {
        return { path: pcmPath, meta: { ...cached, path_basename: basename(pcmPath), cache_hit: true } };
      }
    } catch {
      /* corrupt cache: fall through to re-synthesis */
    }
  }
  const { bytes, serviceBinBasename } = await synthesizeTtsPcm(args, spec);
  const sha256 = sha256Bytes(bytes);
  const tmpPath = `${pcmPath}.tmp-${process.pid}`;
  writeFileSync(tmpPath, bytes);
  renameSync(tmpPath, pcmPath);
  const meta: Record<string, unknown> = {
    kind: "tts_ltvox_pcm_s16le_48k_mono",
    dec: spec.dec,
    source: "tts",
    engine: "ltvox",
    provider: "diis-tts-ltvox-service via src/tts TtsServiceProvider",
    format: { ...PCM_FORMAT },
    voice_id: spec.voice_id,
    style: spec.style,
    sentence_gap_ms: spec.sentence_gap_ms,
    text_ids: spec.text_manifest.map((item) => item.id),
    manifest_sha256: manifestSha,
    sha256,
    bytes: bytes.byteLength,
    duration_ms: Math.round((bytes.byteLength / 2 / PCM_FORMAT.sample_rate) * 1000),
    path_basename: basename(pcmPath),
    service_bin_basename: serviceBinBasename,
    synthesized_at: new Date().toISOString(),
    cache_hit: false,
  };
  writeFileSync(metaPath, JSON.stringify(meta, null, 2) + "\n", "utf8");
  return { path: pcmPath, meta };
}

/** Test/report helper: independent SHA-256 of an existing playback PCM file. */
export function playbackPcmSha256(path: string): string {
  return createHash("sha256").update(readFileSync(path)).digest("hex");
}
