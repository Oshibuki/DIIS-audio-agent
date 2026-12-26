/** DEC-P6-010: E4 TTS playback material helper (manifest digest, PCM segment
 * concatenation, frozen spec validation). Synthesis itself runs against the
 * real ltvox service on the target machine; these E3 tests cover the pure
 * assembly/validation seams without spawning any service. */
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { join } from "node:path";
import { test } from "node:test";

import {
  concatTtsSegments, defaultTtsModelDir, preflightTtsPlaybackPaths, ttsManifestSha256,
  validateTtsPlaybackSpec, type TtsPlaybackArgs, type TtsPlaybackSpec,
} from "../../scripts/acceptance/brg-e4-tts.ts";
import type { PathFS } from "../../src/config/paths.ts";

const REPO_ROOT = join(import.meta.dirname, "..", "..");
const HOME = "/mnt/work/alice";
const ENV = { HOME, DIIS_ROOT: "/opt/diis" };
const SERVICE = `${HOME}/bin/diis-tts-ltvox-service`;
const MODELS = `${HOME}/WorkBuddy/ltvox/models`;

// Virtual filesystem: existence is the only thing the preflight touches.
function virtualFs(existing: readonly string[]): PathFS {
  const present = new Set(existing);
  return {
    exists: (p) => present.has(p),
    realpath: (p) => p,
    isFile: (p) => present.has(p) && !p.endsWith("/models"),
    isDirectory: (p) => present.has(p) && p.endsWith("/models"),
    isExecutable: (p) => present.has(p),
    uidOf: () => 1000,
    modeOf: () => 0o755,
  };
}

function noTtsArgs(overrides: Partial<TtsPlaybackArgs> = {}): TtsPlaybackArgs {
  return { ttsServiceBin: SERVICE, ttsModelDir: MODELS, ttsPcmDir: "/mnt/data/pcm", ...overrides };
}

function frozenSpec(): TtsPlaybackSpec {
  const freeze = JSON.parse(
    readFileSync(join(REPO_ROOT, "evidence", "p6", "brg-e4-freeze.json"), "utf8"),
  ) as { v10?: { tts_playback?: TtsPlaybackSpec } };
  return validateTtsPlaybackSpec(freeze.v10?.tts_playback);
}

test("frozen TTS playback manifest digest matches the registered freeze value", () => {
  const spec = frozenSpec();
  assert.equal(spec.engine, "ltvox");
  assert.equal(spec.format.sample_rate, 48000);
  assert.equal(spec.text_manifest.length, 8);
  assert.equal(ttsManifestSha256(spec), spec.manifest_sha256);
  assert.match(ttsManifestSha256(spec), /^[0-9a-f]{64}$/);
});

test("TTS playback spec rejects non-TTS material, wrong format, or unfrozen flags", () => {
  const spec = frozenSpec();
  assert.throws(() => validateTtsPlaybackSpec({ ...spec, source: "tone" }), /source=tts|real TTS/);
  assert.throws(() => validateTtsPlaybackSpec({ ...spec, engine: "fake" }), /source=tts|real TTS/);
  assert.throws(() => validateTtsPlaybackSpec({ ...spec, format: { sample_rate: 16000, channels: 1, format: "s16le" } }), /48000 mono/);
  assert.throws(() => validateTtsPlaybackSpec({ ...spec, recorded_before_formal_data: false }), /before formal data/);
  assert.throws(() => validateTtsPlaybackSpec({ ...spec, text_manifest: [] }), /text_manifest/);
  assert.throws(() => validateTtsPlaybackSpec({ ...spec, ready_metric: "tone" }), /broadband_rms/);
});

test("TTS 路径预检：~/、${HOME}/、${DIIS_ROOT}/ 与相对模型目录按 provider 口径展开", () => {
  const fs = virtualFs([SERVICE, MODELS, "/opt/diis/models"]);
  const tilde = preflightTtsPlaybackPaths(noTtsArgs(), ENV, fs);
  assert.deepEqual(tilde, { serviceBin: SERVICE, modelDir: MODELS });

  const home = preflightTtsPlaybackPaths(
    noTtsArgs({ ttsServiceBin: "${HOME}/bin/diis-tts-ltvox-service", ttsModelDir: "${HOME}/WorkBuddy/ltvox/models" }),
    ENV,
    fs,
  );
  assert.deepEqual(home, { serviceBin: SERVICE, modelDir: MODELS });

  const root = preflightTtsPlaybackPaths(
    noTtsArgs({ ttsServiceBin: "${DIIS_ROOT}/bin/diis-tts-ltvox-service", ttsModelDir: "${DIIS_ROOT}/models" }),
    ENV,
    virtualFs(["/opt/diis/bin/diis-tts-ltvox-service", "/opt/diis/models"]),
  );
  assert.deepEqual(root, { serviceBin: "/opt/diis/bin/diis-tts-ltvox-service", modelDir: "/opt/diis/models" });

  const rel = preflightTtsPlaybackPaths(
    noTtsArgs({ ttsServiceBin: "build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service", ttsModelDir: "models" }),
    ENV,
    virtualFs(["build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service", "/opt/diis/models"]),
  );
  assert.equal(rel.serviceBin, "build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service");
  assert.equal(rel.modelDir, "/opt/diis/models");
});

test("TTS 路径预检：硬编码家目录仍被拒，缺失目录、/tmp 与缺二进制均报错", () => {
  const fs = virtualFs([SERVICE, MODELS]);
  const hardcodedHome = ["", "home", "alice", "models"].join("/");
  assert.throws(
    () => preflightTtsPlaybackPaths(
      noTtsArgs({ ttsModelDir: hardcodedHome }),
      ENV,
      virtualFs([SERVICE, hardcodedHome]),
    ),
    /hardcoded user home path forbidden/,
  );
  assert.throws(
    () => preflightTtsPlaybackPaths(noTtsArgs({ ttsServiceBin: "/tmp/diis-tts-ltvox-service" }), ENV, virtualFs(["/tmp/diis-tts-ltvox-service", MODELS])),
    /\/tmp forbidden/,
  );
  assert.throws(
    () => preflightTtsPlaybackPaths(noTtsArgs({ ttsModelDir: "/tmp/ltvox/models" }), ENV, virtualFs([SERVICE, "/tmp/ltvox/models"])),
    /\/tmp forbidden/,
  );
  assert.throws(
    () => preflightTtsPlaybackPaths(noTtsArgs({ ttsModelDir: "~/missing/models" }), ENV, fs),
    /does not exist/,
  );
  assert.throws(
    () => preflightTtsPlaybackPaths(noTtsArgs({ ttsModelDir: "" }), ENV, fs),
    /non-empty string/,
  );
  assert.throws(
    () => preflightTtsPlaybackPaths(noTtsArgs({ ttsServiceBin: "~/bin/missing-service" }), ENV, fs),
    /TTS service binary missing/,
  );
});

test("defaultTtsModelDir 保留 LTVOX_MODEL_DIR 可移植写法，由预检展开", () => {
  const prev = process.env.LTVOX_MODEL_DIR;
  try {
    process.env.LTVOX_MODEL_DIR = "~/WorkBuddy/ltvox/models";
    assert.equal(defaultTtsModelDir(), "~/WorkBuddy/ltvox/models");
    const resolved = preflightTtsPlaybackPaths(
      noTtsArgs({ ttsModelDir: defaultTtsModelDir() }),
      ENV,
      virtualFs([SERVICE, MODELS]),
    );
    assert.equal(resolved.modelDir, MODELS);
  } finally {
    if (prev === undefined) delete process.env.LTVOX_MODEL_DIR;
    else process.env.LTVOX_MODEL_DIR = prev;
  }
});

test("concatTtsSegments inserts even s16le silence gaps and rejects malformed chunks", () => {
  const merged = concatTtsSegments([Uint8Array.from([1, 2]), Uint8Array.from([3, 4])], 4);
  assert.deepEqual([...merged], [1, 2, 0, 0, 0, 0, 3, 4]);
  const contiguous = concatTtsSegments([Uint8Array.from([5, 6])], 4);
  assert.deepEqual([...contiguous], [5, 6]);
  assert.throws(() => concatTtsSegments([Uint8Array.from([1])], 4), /aligned/);
  assert.throws(() => concatTtsSegments([Uint8Array.from([1, 2])], 3), /aligned/);
  assert.throws(() => concatTtsSegments([], 4), /no segments/);
  assert.throws(() => concatTtsSegments([Uint8Array.from([1, 2]), new Uint8Array(0)], 4), /no PCM/);
});
