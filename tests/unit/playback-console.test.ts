/** Issue #75 (P6-V6): local Web console (ADR-013) — loopback-only bind,
 * 0600 token-file auth, real HTTP page/API serving AEC health, near-end, gate
 * reason and stop receipt, degraded states and explicit-stop source. */
import assert from "node:assert/strict";
import { chmodSync, existsSync, mkdtempSync, readFileSync, rmSync, statSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";

import { MockPlaybackControl } from "../../src/testing/mocks/mock-playback-control.ts";
import { startPlaybackConsole, type PlaybackConsoleHandle } from "../../src/playback/web-console.ts";

function authHeaders(token: string): Record<string, string> {
  return { Authorization: `Bearer ${token}` };
}

async function withConsole<T>(
  backend: MockPlaybackControl,
  fn: (handle: PlaybackConsoleHandle, tokenFile: string) => Promise<T>,
): Promise<T> {
  const dir = mkdtempSync(join(tmpdir(), "diis-console-"));
  const tokenFile = join(dir, "run", "control.token");
  const handle = await startPlaybackConsole({ backend, tokenFile, port: 0 });
  try {
    return await fn(handle, tokenFile);
  } finally {
    await handle.close();
    rmSync(dir, { recursive: true, force: true });
  }
}

test("console refuses non-loopback binds before creating a token file", async () => {
  const dir = mkdtempSync(join(tmpdir(), "diis-console-"));
  try {
    const tokenFile = join(dir, "control.token");
    for (const bind of ["0.0.0.0", "::", "localhost", "192.168.1.10"]) {
      await assert.rejects(
        startPlaybackConsole({ backend: new MockPlaybackControl(), bind, tokenFile, port: 0 }),
        /127\.0\.0\.1/,
      );
    }
    assert.equal(existsSync(tokenFile), false);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test("console creates/uses a 0600 token file and rejects loosened permissions", async () => {
  const dir = mkdtempSync(join(tmpdir(), "diis-console-"));
  const tokenFile = join(dir, "run", "control.token");
  const backend = new MockPlaybackControl();
  let handle: PlaybackConsoleHandle | undefined;
  try {
    handle = await startPlaybackConsole({ backend, tokenFile, port: 0 });
    const firstToken = handle.token;
    assert.match(firstToken, /^[0-9a-f]{64}$/);
    assert.equal(statSync(tokenFile).mode & 0o777, 0o600);
    assert.equal(readFileSync(tokenFile, "utf8").trim(), firstToken);
    await handle.close();
    handle = undefined;

    handle = await startPlaybackConsole({ backend, tokenFile, port: 0 });
    assert.equal(handle.token, firstToken);
    await handle.close();
    handle = undefined;

    chmodSync(tokenFile, 0o644);
    await assert.rejects(
      startPlaybackConsole({ backend, tokenFile, port: 0 }),
      /0600/,
    );
  } finally {
    if (handle) await handle.close();
    rmSync(dir, { recursive: true, force: true });
  }
});

test("console serves the real page and authenticated status/stop APIs", async () => {
  const backend = new MockPlaybackControl({
    playback_tx_id: "tx-console-1",
    playing: true,
    has_session: true,
    aec_health: "CONVERGED",
    near_end: "NEAR_END",
    reference_gap: false,
    reverse_generation: 4,
    gate_reason: "OK",
    last_interrupt: true,
    barge_in_state: "ARMED",
    reason_counts: { NO_NEAR_END: 120, TOO_SHORT: 3, OK: 1 },
    submitted_frontier: 4800,
    clock: () => process.hrtime.bigint(),
  });
  await withConsole(backend, async (handle) => {
    assert.equal(handle.bind, "127.0.0.1");
    assert.match(handle.url, /^http:\/\/127\.0\.0\.1:\d+\/$/);

    const pageRes = await fetch(handle.url);
    assert.equal(pageRes.status, 200);
    const html = await pageRes.text();
    for (const marker of [
      'id="aec-health"', 'id="near-end"', 'id="gate-reason"',
      'id="barge-in-state"', 'id="reason-counts"',
      'id="receipt-tx"', 'id="receipt-accepted-ns"', 'id="receipt-frontier"',
      'id="stop-button"', 'id="physical-silence-card"', 'id="degraded"',
      "explicit_stop_only", "无播放",
    ]) {
      assert.ok(html.includes(marker), `page must contain ${marker}`);
    }
    assert.doesNotMatch(html, /<script[^>]+src=/);
    assert.doesNotMatch(html, /<link[^>]+href=/);

    const unauthStatus = await fetch(`${handle.url}api/status`);
    assert.equal(unauthStatus.status, 401);
    const badAuthStatus = await fetch(`${handle.url}api/status`, {
      headers: authHeaders("wrong-token"),
    });
    assert.equal(badAuthStatus.status, 401);

    const statusRes = await fetch(`${handle.url}api/status`, {
      headers: authHeaders(handle.token),
    });
    assert.equal(statusRes.status, 200);
    const status = await statusRes.json() as Record<string, unknown>;
    assert.equal(status.aec_health, "CONVERGED");
    assert.equal(status.near_end, "NEAR_END");
    assert.equal(status.gate_reason, "OK");
    assert.equal(status.barge_in_state, "ARMED");
    assert.deepEqual(status.reason_counts, {
      OK: 1, NOT_PLAYING: 0, AEC_UNAVAILABLE: 0, AEC_NOT_CONVERGED: 0,
      REFERENCE_GAP: 0, NEAR_END_UNKNOWN: 0, NO_NEAR_END: 120,
      REVERSE_GENERATION_MISMATCH: 0, TOO_SHORT: 3,
    });
    assert.equal(status.playing, true);
    assert.equal(status.stop_receipt, null);
    assert.equal(status.physical_silence, null);

    const stopWithoutAuth = await fetch(`${handle.url}api/stop`, { method: "POST" });
    assert.equal(stopWithoutAuth.status, 401);

    const stopRes = await fetch(`${handle.url}api/stop`, {
      method: "POST",
      headers: authHeaders(handle.token),
    });
    assert.equal(stopRes.status, 200);
    const stopBody = await stopRes.json() as Record<string, unknown>;
    assert.equal(stopBody.type, "playback.stop_receipt");
    assert.equal(stopBody.source, "non_voice_confirmation");
    const receipt = stopBody.receipt as Record<string, unknown>;
    assert.deepEqual(Object.keys(receipt).sort(), [
      "accepted_ns", "playback_tx_id", "submitted_frontier",
    ]);
    assert.equal(receipt.playback_tx_id, "tx-console-1");
    assert.equal(receipt.submitted_frontier, 4800);
    assert.match(String(receipt.accepted_ns), /^[0-9]{1,20}$/);
    assert.deepEqual(backend.stopSources, ["non_voice_confirmation"]);

    const afterRes = await fetch(`${handle.url}api/status`, {
      headers: authHeaders(handle.token),
    });
    const after = await afterRes.json() as Record<string, unknown>;
    assert.equal(after.playing, false);
    assert.deepEqual(after.stop_receipt, receipt);
    assert.equal(after.physical_silence, null);
    assert.equal(after.last_stop_source, "non_voice_confirmation");

    const repeatRes = await fetch(`${handle.url}api/stop`, {
      method: "POST",
      headers: authHeaders(handle.token),
    });
    const repeatBody = await repeatRes.json() as Record<string, unknown>;
    assert.deepEqual(repeatBody.receipt, receipt);
    assert.equal(backend.stopSources.length, 1);
  });
});

test("console status degrades with no AEC and no playback, and rejects wrong methods", async () => {
  const backend = new MockPlaybackControl({
    has_session: false,
    playing: false,
    aec_health: "UNAVAILABLE",
    near_end: "UNKNOWN",
    gate_reason: "NOT_PLAYING",
    submitted_frontier: 0,
  });
  await withConsole(backend, async (handle) => {
    const statusRes = await fetch(`${handle.url}api/status`, {
      headers: authHeaders(handle.token),
    });
    assert.equal(statusRes.status, 200);
    const status = await statusRes.json() as Record<string, unknown>;
    assert.equal(status.has_session, false);
    assert.equal(status.playing, false);
    assert.equal(status.aec_health, "UNAVAILABLE");
    assert.equal(status.near_end, "UNKNOWN");
    assert.equal(status.gate_reason, "NOT_PLAYING");
    assert.equal(status.barge_in_state, "DISARMED");

    const wrongMethod = await fetch(`${handle.url}api/status`, {
      method: "POST",
      headers: authHeaders(handle.token),
    });
    assert.equal(wrongMethod.status, 405);
    const missing = await fetch(`${handle.url}api/does-not-exist`, {
      headers: authHeaders(handle.token),
    });
    assert.equal(missing.status, 404);
    const html = await (await fetch(handle.url)).text();
    assert.ok(html.includes("AEC 不可用"));
    assert.ok(html.includes("无播放"));
    assert.ok(html.includes('data-field="barge_in_state"'));
    assert.ok(html.includes('data-field="reason_counts"'));
  });
});
