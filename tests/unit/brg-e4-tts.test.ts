/** DEC-P6-010: E4 TTS playback material helper (manifest digest, PCM segment
 * concatenation, frozen spec validation). Synthesis itself runs against the
 * real ltvox service on the target machine; these E3 tests cover the pure
 * assembly/validation seams without spawning any service. */
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { join } from "node:path";
import { test } from "node:test";

import {
  concatTtsSegments, ttsManifestSha256, validateTtsPlaybackSpec,
  type TtsPlaybackSpec,
} from "../../scripts/acceptance/brg-e4-tts.ts";

const REPO_ROOT = join(import.meta.dirname, "..", "..");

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
