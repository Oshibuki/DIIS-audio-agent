/** Issue #75 (P6-V6): TS control-plane client contract test on the Mock path.
 * The real PlaybackControlClient speaks framed JSON over a UDS to an in-test
 * mock control server; assertions cover StopReceipt's frozen three-field shape,
 * query/event delivery, idempotent repeat stop, and physical silence as a
 * separate fact (never mixed into accepted_ns). */
import assert from "node:assert/strict";
import { mkdtempSync, rmSync } from "node:fs";
import net from "node:net";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";

import { encodeFrame, FrameDecoder } from "../../src/ipc/framing.ts";
import { negotiateHello } from "../../src/ipc/handshake.ts";
import { PlaybackControlClient } from "../../src/playback/control-client.ts";
import type {
  PlaybackControlStatus, PlaybackPhysicalSilence,
} from "../../src/playback/types.ts";
import type { StopReceipt } from "../../schemas/diis-v0.3.schema.ts";

interface MockState {
  status: PlaybackControlStatus;
  frontier: number;
  clock_ns: bigint;
  eventsSent: number;
  stopReasons: string[];
  physicalRequests: Array<{ method: string; observed_ns: string }>;
  malformedReceipt: boolean;
  eventLog: unknown[];
}

function activeStatus(over: Partial<PlaybackControlStatus> = {}): PlaybackControlStatus {
  return {
    has_session: true,
    playing: true,
    playback_tx_id: "tx-contract-1",
    session_id: "s1",
    epoch: 0,
    aec_health: "CONVERGED",
    near_end: "NEAR_END",
    reference_gap: false,
    reverse_generation: 7,
    gate_reason: "OK",
    last_interrupt: false,
    barge_in_state: "ARMED",
    reason_counts: {
      OK: 0, NOT_PLAYING: 0, AEC_UNAVAILABLE: 0, AEC_NOT_CONVERGED: 0,
      REFERENCE_GAP: 0, NEAR_END_UNKNOWN: 0, NO_NEAR_END: 0,
      REVERSE_GENERATION_MISMATCH: 0, TOO_SHORT: 0,
    },
    stop_receipt: null,
    physical_silence: null,
    last_stop_source: null,
    ...over,
  };
}

function makeState(over: Partial<MockState> = {}): MockState {
  return {
    status: activeStatus(),
    frontier: 4800,
    clock_ns: 1_000_000_000n,
    eventsSent: 0,
    stopReasons: [],
    physicalRequests: [],
    malformedReceipt: false,
    eventLog: [],
    ...over,
  };
}

function writeMessage(socket: net.Socket, message: unknown): void {
  if (socket.destroyed) return;
  socket.write(Buffer.from(encodeFrame(message)));
}

function eventEnvelope(state: MockState, type: string, payload: Record<string, unknown>, ts: string): Record<string, unknown> {
  state.eventsSent += 1;
  const envelope = {
    protocol_version: "0.3",
    event_id: `evt-${state.eventsSent}`,
    correlation_id: state.status.playback_tx_id,
    session_id: state.status.session_id,
    epoch: state.status.epoch,
    monotonic_timestamp_ns: ts,
    type,
    payload,
  };
  state.eventLog.push(envelope);
  return envelope;
}

function handleCommand(state: MockState, socket: net.Socket, message: Record<string, unknown>): void {
  const request_id = typeof message.request_id === "number" ? message.request_id : undefined;
  const reply = (body: Record<string, unknown>) =>
    writeMessage(socket, { ...body, ...(request_id !== undefined ? { request_id } : {}) });
  const type = message.type;

  if (type === "playback.status") {
    reply({ type: "playback.status", status: state.status });
    return;
  }
  if (type === "playback.explicit_stop") {
    const reason = typeof message.reason === "string" && message.reason.length > 0
      ? message.reason : "non_voice_confirmation";
    if (state.status.stop_receipt) {
      // Idempotent repeat: return the first receipt and no second event.
      reply({ type: "playback.stop_receipt", receipt: state.status.stop_receipt, source: reason });
      return;
    }
    state.clock_ns += 10_000_000n;
    const accepted_ns = state.clock_ns.toString();
    const receipt: StopReceipt = state.malformedReceipt
      ? { playback_tx_id: state.status.playback_tx_id, accepted_ns, submitted_frontier: -1 }
      : { playback_tx_id: state.status.playback_tx_id, accepted_ns, submitted_frontier: state.frontier };
    state.stopReasons.push(reason);
    state.status = {
      ...state.status,
      playing: false,
      gate_reason: "NOT_PLAYING",
      stop_receipt: receipt,
      last_stop_source: reason,
    };
    reply({ type: "playback.stop_receipt", receipt, source: reason });
    writeMessage(socket, eventEnvelope(state, "playback.stop_accepted", {
      playback_tx_id: receipt.playback_tx_id,
      submitted_frontier: receipt.submitted_frontier,
    }, receipt.accepted_ns));
    return;
  }
  if (type === "playback.record_physical_silence") {
    const method = message.method;
    const observed_ns = message.observed_ns;
    if (typeof method !== "string" || typeof observed_ns !== "string" || !state.status.stop_receipt) {
      reply({ type: "playback.error", code: "INVALID_ARGUMENT", message: "invalid physical silence request" });
      return;
    }
    state.physicalRequests.push({ method, observed_ns });
    const fact: PlaybackPhysicalSilence = {
      playback_tx_id: state.status.playback_tx_id,
      method: method as PlaybackPhysicalSilence["method"],
      observed_ns,
      drain_complete_ns: "21333333",
      discarded_unwritten: 16,
      drain_zero_frames: 3,
      submitted_frames: 20,
      written_frames: 4,
      discarded_stale_frames: 0,
      ledger_identity_ok: true,
    };
    state.status = { ...state.status, physical_silence: fact };
    reply({ type: "playback.physical_silence", physical_silence: fact });
    writeMessage(socket, eventEnvelope(state, "playback.physical_silence", {
      playback_tx_id: fact.playback_tx_id,
      method: fact.method,
    }, observed_ns));
    return;
  }
  reply({ type: "playback.error", code: "UNSUPPORTED", message: `unknown type: ${String(type)}` });
}

async function withMockControlServer<T>(
  state: MockState,
  fn: (socketPath: string) => Promise<T>,
): Promise<T> {
  const dir = mkdtempSync(join(tmpdir(), "diis-playback-control-"));
  const socketPath = join(dir, "control.sock");
  const sockets = new Set<net.Socket>();
  const server = net.createServer((socket) => {
    sockets.add(socket);
    const decoder = new FrameDecoder();
    let helloDone = false;
    socket.on("close", () => sockets.delete(socket));
    socket.on("error", () => sockets.delete(socket));
    socket.on("data", (chunk: Buffer) => {
      let messages: unknown[];
      try {
        messages = decoder.push(new Uint8Array(chunk));
      } catch {
        socket.destroy();
        return;
      }
      for (const raw of messages) {
        if (typeof raw !== "object" || raw === null || Array.isArray(raw)) continue;
        const message = raw as Record<string, unknown>;
        if (!helloDone) {
          const ack = negotiateHello(message);
          writeMessage(socket, ack);
          helloDone = ack.accepted;
          if (!ack.accepted) socket.destroy();
          continue;
        }
        if (!("type" in message)) {
          writeMessage(socket, { type: "playback.error", code: "INVALID_ARGUMENT", message: "type required" });
          continue;
        }
        handleCommand(state, socket, message);
      }
    });
  });
  await new Promise<void>((resolve, reject) => {
    server.once("error", reject);
    server.listen(socketPath, () => resolve());
  });
  try {
    return await fn(socketPath);
  } finally {
    for (const socket of sockets) socket.destroy();
    await new Promise<void>((resolve) => server.close(() => resolve()));
    rmSync(dir, { recursive: true, force: true });
  }
}

test("TS control client queries degraded status when no AEC / no playback", async () => {
  const state = makeState({
    status: activeStatus({
      has_session: false,
      playing: false,
      aec_health: "UNAVAILABLE",
      near_end: "UNKNOWN",
      gate_reason: "NOT_PLAYING",
    }),
  });
  await withMockControlServer(state, async (socketPath) => {
    const client = await PlaybackControlClient.connect(socketPath);
    try {
      const status = await client.status();
      assert.equal(status.has_session, false);
      assert.equal(status.playing, false);
      assert.equal(status.aec_health, "UNAVAILABLE");
      assert.equal(status.near_end, "UNKNOWN");
      assert.equal(status.gate_reason, "NOT_PLAYING");
      assert.equal(status.stop_receipt, null);
      assert.equal(status.physical_silence, null);
      assert.deepEqual(client.takeEvents(), []);
    } finally {
      client.close();
    }
  });
});

test("TS control client receives three-field StopReceipt and playback.stop_accepted event", async () => {
  const state = makeState();
  await withMockControlServer(state, async (socketPath) => {
    const client = await PlaybackControlClient.connect(socketPath);
    try {
      const receipt = await client.explicitStop();
      assert.deepEqual(Object.keys(receipt).sort(), [
        "accepted_ns", "playback_tx_id", "submitted_frontier",
      ]);
      assert.equal(receipt.playback_tx_id, "tx-contract-1");
      assert.equal(receipt.submitted_frontier, 4800); // mock ledger last end_sample
      assert.match(receipt.accepted_ns, /^[0-9]{1,20}$/);
      assert.deepEqual(state.stopReasons, ["non_voice_confirmation"]);

      const event = await client.nextEvent(1000);
      assert.equal(event.type, "playback.stop_accepted");
      assert.equal(event.protocol_version, "0.3");
      assert.equal(event.correlation_id, "tx-contract-1");
      assert.equal(event.session_id, "s1");
      assert.equal(event.epoch, 0);
      assert.equal(event.monotonic_timestamp_ns, receipt.accepted_ns);
      assert.deepEqual(event.payload, {
        playback_tx_id: "tx-contract-1",
        submitted_frontier: 4800,
      });
      assert.deepEqual(Object.keys(event.payload).sort(), ["playback_tx_id", "submitted_frontier"]);

      const status = await client.status();
      assert.equal(status.playing, false);
      assert.deepEqual(status.stop_receipt, receipt);
      assert.equal(status.physical_silence, null);
      assert.equal(status.last_stop_source, "non_voice_confirmation");
      assert.equal(status.barge_in_state, "ARMED");
      assert.equal(status.reason_counts.OK, 0);
      assert.equal(Object.keys(status.reason_counts).length, 9);
    } finally {
      client.close();
    }
  });
});

test("TS control client repeated stop is idempotent and delivers one event", async () => {
  const state = makeState();
  await withMockControlServer(state, async (socketPath) => {
    const client = await PlaybackControlClient.connect(socketPath);
    try {
      const first = await client.explicitStop();
      const firstEvent = await client.nextEvent(1000);
      assert.equal(firstEvent.type, "playback.stop_accepted");
      const second = await client.explicitStop();
      assert.deepEqual(second, first);
      assert.equal(second.accepted_ns, first.accepted_ns);
      assert.equal(state.stopReasons.length, 1);
      assert.equal(state.eventsSent, 1);
      await new Promise((resolve) => setImmediate(resolve));
      assert.deepEqual(client.takeEvents(), []);
    } finally {
      client.close();
    }
  });
});

test("TS control client records physical silence separately from stop accepted", async () => {
  const state = makeState();
  await withMockControlServer(state, async (socketPath) => {
    const client = await PlaybackControlClient.connect(socketPath);
    try {
      const receipt = await client.explicitStop();
      const stopEvent = await client.nextEvent(1000);
      assert.equal(stopEvent.type, "playback.stop_accepted");

      const observed_ns = (BigInt(receipt.accepted_ns) + 30_000_000n).toString();
      const silence = await client.recordPhysicalSilence("external_loopback", observed_ns);
      assert.equal(silence.playback_tx_id, receipt.playback_tx_id);
      assert.equal(silence.method, "external_loopback");
      assert.equal(silence.observed_ns, observed_ns);
      assert.notEqual(silence.observed_ns, receipt.accepted_ns);
      assert.equal(silence.drain_complete_ns, "21333333");
      assert.equal(silence.discarded_unwritten, 16);
      assert.equal(silence.drain_zero_frames, 3);
      assert.equal(silence.ledger_identity_ok, true);
      assert.deepEqual(state.physicalRequests, [
        { method: "external_loopback", observed_ns },
      ]);

      const silenceEvent = await client.nextEvent(1000);
      assert.equal(silenceEvent.type, "playback.physical_silence");
      assert.equal(silenceEvent.monotonic_timestamp_ns, observed_ns);
      assert.deepEqual(silenceEvent.payload, {
        playback_tx_id: receipt.playback_tx_id,
        method: "external_loopback",
      });

      // The receipt stays a separate three-field fact.
      assert.deepEqual(Object.keys(receipt).sort(), [
        "accepted_ns", "playback_tx_id", "submitted_frontier",
      ]);
      const status = await client.status();
      assert.deepEqual(status.stop_receipt, receipt);
      assert.deepEqual(status.physical_silence, silence);
    } finally {
      client.close();
    }
  });
});

test("TS control client rejects a malformed StopReceipt at the boundary", async () => {
  const state = makeState({ malformedReceipt: true });
  await withMockControlServer(state, async (socketPath) => {
    const client = await PlaybackControlClient.connect(socketPath);
    try {
      await assert.rejects(client.explicitStop(), /submitted_frontier/);
    } finally {
      client.close();
    }
  });
});
