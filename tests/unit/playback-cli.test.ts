import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { existsSync } from "node:fs";
import { test } from "node:test";

const cli = process.env.DIIS_PLAYBACK_CLI ?? "build/native/audio-worker/diis_playback_cli";

function run(args: string[]): string {
  if (!existsSync(cli)) throw new Error(`missing playback CLI: ${cli} (build native first)`);
  return execFileSync(cli, args, { encoding: "utf8" });
}

test("explicit_stop CLI returns Stop Accepted and never claims Physical Silence", () => {
  const out = run(["explicit_stop"]);
  const ack = JSON.parse(out);
  assert.equal(ack.type, "playback.stop_accepted");
  assert.equal(ack.state, "stop_accepted");
  assert.equal(ack.physical_silence, false);
  assert.doesNotMatch(out, /physical silence/i);
});

test("repeated stop is idempotent", () => {
  const ack = JSON.parse(run(["stop_twice"]));
  assert.equal(ack.stop_requests, 2);
  assert.equal(ack.stop_transitions, 1);
});

test("no new data is submitted after stop", () => {
  const ack = JSON.parse(run(["stop_then_submit"]));
  assert.equal(ack.submitted_after_stop, false);
});
