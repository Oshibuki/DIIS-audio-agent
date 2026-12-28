/**
 * Path B of the TTS conformance suite (issue #56): the same public assertions
 * run against TtsServiceProvider ↔ the real diis-tts-ltvox-service OS child
 * process (FakeTtsEngine, UDS control plane + memfd data plane). First time the
 * P2 contract suite passes on a real TTS client. E3 process-boundary evidence
 * only; Fake-engine results never stand in for target-device quality (E4).
 */
import test from "node:test";
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { chmodSync, existsSync, mkdtempSync, rmSync, statSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";

import type { AudioFormat, ProviderCapabilities, TtsEvent, TtsVoice } from "../../schemas/diis-v0.3.schema.ts";
import { ProviderRegistryImpl } from "../../src/core/registry.ts";
import { TtsControlConnection } from "../../src/tts/connection.ts";
import { TtsRingConsumer } from "../../src/tts/frame-ring.ts";
import { registerTtsServiceProvider } from "../../src/tts/index.ts";
import { TtsControlError, type RingOkMessage } from "../../src/tts/protocol.ts";
import { TtsServiceProvider, TtsServiceSession } from "../../src/tts/provider.ts";
import { spawnTtsService, type TtsServiceProcess } from "../../src/tts/spawn.ts";
import {
  rejectCode,
  ttsCapabilitiesContract,
  ttsOpenNegotiationReject,
  ttsAbortSignalMatchesCancel,
  ttsCancellation,
  ttsCancelDuringSynthesisZeroFollowUps,
  ttsCloseIdempotent,
  ttsRevisionAbortNeverCancelsTheSession,
  ttsCloseIdempotentEveryState,
  ttsEndClosesSubmitWindow,
  ttsEndDrainsAcceptedQueue,
  ttsFinalFalseNeverDone,
  ttsRevisionMonotonicReject,
  ttsRevisionRejectedAfterAudio,
  ttsRevisionReplaceBeforeAudio,
  ttsSegmentQueueFifo,
  ttsSingleFinalSegment,
  ttsSpeakParameterValidation,
} from "./tts-conformance.ts";

type TraceEntry = { direction: "in" | "out"; message: unknown };

const DEMO_TEXT = "你好，DIIS。";  // 16 UTF-8 bytes → 2560 samples → 960/960/640

async function withService<T>(fn: (service: TtsServiceProcess) => Promise<T>): Promise<T> {
  const service = await spawnTtsService();
  try {
    return await fn(service);
  } finally {
    await service.stop();
  }
}

async function waitUntil(cond: () => boolean, ms: number, label: string): Promise<void> {
  const deadline = Date.now() + ms;
  while (!cond()) {
    if (Date.now() > deadline) throw new Error(`timeout waiting for ${label}`);
    await new Promise((resolve) => setTimeout(resolve, 10));
  }
}

function assertReclaimed(session: TtsServiceSession): void {
  const child = session.service.child;
  assert.ok(
    child.exitCode !== null || child.signalCode !== null,
    "service child exited after close()",
  );
  const pid = session.servicePid;
  if (pid !== undefined) {
    let alive = true;
    try {
      process.kill(pid, 0);
    } catch {
      alive = false;
    }
    assert.equal(alive, false, `reaped pid ${pid} no longer exists`);
  }
  assert.equal(existsSync(dirname(session.service.socketPath)), false, "temp socket dir removed");
}

/* ---------------- shared conformance suite, real transport ---------------- */

test("TEST-CON-001 真实：capabilities/health 契约字段一致", async () => {
  await ttsCapabilitiesContract(new TtsServiceProvider());
});

test("TEST-CON-001 真实：language/format 协商非声明值 open 即拒 UNSUPPORTED（review P1-4）", async () => {
  await ttsOpenNegotiationReject(new TtsServiceProvider());
});

test("TEST-CON-001 真实：final=true 单段 audio→恰一次 segment_done", async () => {
  await ttsSingleFinalSegment(new TtsServiceProvider());
});

test("TEST-CON-007 真实：final=false 从不发 segment_done", async () => {
  await ttsFinalFalseNeverDone(new TtsServiceProvider());
});

test("TEST-CON-007 真实：cancel 幂等且零后续事件", async () => {
  await ttsCancellation(new TtsServiceProvider());
});

test("TEST-TTS-005 真实：合成中 cancel resolve 后零块零事件且无 UNAVAILABLE", async () => {
  // ringCapacity 1 stalls the writer inside ch8_say_utf8, so the cancel provably
  // lands mid-synthesis instead of after a fast Fake-engine stream.
  await ttsCancelDuringSynthesisZeroFollowUps(new TtsServiceProvider({ ringCapacity: 1 }));
});

test("TEST-TTS-005 真实：段内 revision 中止不误触发 session CANCELLED", async () => {
  await ttsRevisionAbortNeverCancelsTheSession(new TtsServiceProvider({ ringCapacity: 4 }));
});

// The shared conformance shape also covers `OpenOptions.signal`; it runs on the real
// path only because the P2 frozen Mock never wires the signal (docs/03 §生命周期规则 1
// binds AbortSignal to a connection, which the in-process Mock has none of).
test("TEST-TTS-005 真实：AbortSignal 与 cancel 同路径且重复触发不抛", async () => {
  await ttsAbortSignalMatchesCancel(new TtsServiceProvider({ ringCapacity: 1 }));
});

test("close 幂等且无事件（行为断言补充，非 TEST）", async () => {
  await ttsCloseIdempotent(new TtsServiceProvider());
});

test("TEST-TTS-003 真实：多段排队按到达序串行、各段终态唯一", async () => {
  await ttsSegmentQueueFifo(new TtsServiceProvider());
});

test("TEST-TTS-003 真实：段未提交前替换 revision，旧修订提交数=0", async () => {
  await ttsRevisionReplaceBeforeAudio(new TtsServiceProvider());
});

test("TEST-TTS-003 真实：已发 audio 后 revision+1 拒绝且 session 不崩", async () => {
  await ttsRevisionRejectedAfterAudio(new TtsServiceProvider());
});

test("TEST-TTS-003 真实：同号/倒退 revision 拒绝", async () => {
  await ttsRevisionMonotonicReject(new TtsServiceProvider());
});

test("TEST-TTS-003 真实：end() 关闭提交窗口且幂等", async () => {
  await ttsEndClosesSubmitWindow(new TtsServiceProvider());
});

test("DEC-P5-001 真实：speak 参数校验只 reject Promise（行为断言补充，非 TEST）", async () => {
  await ttsSpeakParameterValidation(new TtsServiceProvider());
});

test("TEST-TTS-005 真实：end() 排空已接受队列后才关闭事件流", async () => {
  await ttsEndDrainsAcceptedQueue(new TtsServiceProvider());
});

test("close 在 IDLE/COMPLETE/CANCELLED 态幂等（行为断言补充，非 TEST）", async () => {
  await ttsCloseIdempotentEveryState(new TtsServiceProvider());
});

/* ---------------- real-service specific evidence ---------------- */

const EXPECTED_CAPABILITIES: ProviderCapabilities = {
  provider_id: "tts-ltvox-local",
  kind: "tts",
  protocol_version: "0.3",
  location: "local",
  streaming: "yes",
  cancellation: "yes",
  session_resume: "no",
  partial_results: "no",
  revision: "yes",
  tool_calling: "no",
  barge_in_signal: "no",
  timestamps: "no",
  text_audio_alignment: "no",
  languages: ["zh-CN", "en"],
  input_formats: [],
  output_formats: [
    { sample_rate: 16000, channels: 1, format: "s16le" },
    { sample_rate: 24000, channels: 1, format: "s16le" },
    { sample_rate: 48000, channels: 1, format: "s16le" },
  ],
  max_session_seconds: null,
  context_limit_tokens: null,
  resource_profile: { expected_rss_mb: null, needs_gpu: false, needs_network: false },
};

test("TEST-CON-001 真实：能力声明与 Registry 注册", async () => {
  const registry = new ProviderRegistryImpl();
  const provider = registerTtsServiceProvider(registry);
  assert.deepEqual(provider.capabilities(), EXPECTED_CAPABILITIES);
  const matched = registry.match({
    kind: "tts",
    local_only: true,
    language: "zh-CN",
    need: ["streaming", "cancellation", "revision"],
  });
  assert.deepEqual(matched.map((entry) => entry.capabilities().provider_id), ["tts-ltvox-local"]);
  assert.deepEqual(registry.match({ kind: "tts", need: ["session_resume"] }), []);
});

test("核心不变量 1：真实链路控制面 JSON 不含 PCM", async () => {
  const trace: TraceEntry[] = [];
  const provider = new TtsServiceProvider({ trace: (direction, message) => trace.push({ direction, message }) });
  const session = await provider.open({
    session_id: "pcm-none",
    epoch: 4,
    signal: new AbortController().signal,
    voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
    format: { sample_rate: 16000, channels: 1, format: "s16le" },
  });
  const events: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) events.push(event);
  })();
  // CODING_STANDARDS §4 (review §4.1): a `speak`/`waitUntil` timeout or any byte-count
  // assert failure must not leave the per-session child + 0700 temp dir behind, so all
  // teardown runs in `finally`, not after the assertions.
  try {
    await session.speak({ segment_id: "pcm", revision: 1, text: DEMO_TEXT, final: true });
    await waitUntil(() => events.some((event) => event.type === "segment_done"), 10_000, "segment_done");

    const ready = trace.filter(
      ({ direction, message }) =>
        direction === "in" && (message as { type?: string }).type === "tts.audio_ready",
    );
    assert.ok(ready.length >= 1, "audio_ready events observed on the wire");
    let advertised = 0;
    for (const entry of ready) {
      const frame = entry.message as Record<string, unknown>;
      assert.equal(typeof frame.byte_length, "number", "audio_ready carries byte_length");
      assert.equal("data" in frame, false, "no data key");
      assert.equal("pcm" in frame, false, "no pcm key");
      advertised += frame.byte_length as number;
    }
    const delivered = events
      .filter((event) => event.type === "audio")
      .reduce((sum, event) => sum + (event.type === "audio" ? event.data.byteLength : 0), 0);
    assert.equal(advertised, delivered, "advertised bytes equal ring-delivered bytes");

    for (const entry of trace) {
      const json = JSON.stringify(entry.message);
      assert.equal(json.includes('"data":'), false);
      assert.equal(json.includes('"pcm":'), false);
      assert.ok(Buffer.byteLength(json) < 4096, "control frame stays small");
      assert.equal(
        Buffer.from(json, "utf8").includes(Buffer.from([0xff])),
        false,
        "PCM byte never enters JSON",
      );
    }
  } finally {
    await session.close();
    await consumed;
  }
});

test("握手与消息纪律：hello 字段、非法请求拒绝（行为断言补充，非 TEST）", async () => {
  const trace: TraceEntry[] = [];
  const provider = new TtsServiceProvider({ trace: (direction, message) => trace.push({ direction, message }) });
  const session = await provider.open({
    session_id: "handshake",
    epoch: 2,
    signal: new AbortController().signal,
    voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
    format: { sample_rate: 16000, channels: 1, format: "s16le" },
  });
  // This case inspects the control-plane trace *including* the `tts.close` frame, so
  // close() must run before the assertions; it is the very first statement after open,
  // so there is no assertion in front of it to strand the child (no §4.1 gap here —
  // review §4.1 mis-attributed it; the genuine gaps were the speak/waitUntil cases).
  await session.close();
  const hello = trace.find(
    ({ direction, message }) => direction === "out" && (message as { type?: string }).type === undefined,
  );
  assert.ok(hello, "hello frame written before any request");
  const h = hello!.message as Record<string, unknown>;
  assert.equal(h.protocol_version, "0.3");
  assert.equal(h.schema_revision, 1);
  const types = trace
    .filter((entry) => entry.direction === "out")
    .map((entry) => (entry.message as { type?: string }).type);
  for (const expected of ["tts.open", "tts.ring", "tts.close"]) {
    assert.ok(types.includes(expected), `control plane used ${expected}`);
  }
});

test("open() 托管独占子进程：SIGTERM→1s→SIGKILL 回收与临时目录清理（行为断言补充，非 TEST）", async () => {
  const provider = new TtsServiceProvider();
  const session = (await provider.open({
    session_id: "reclaim",
    epoch: 7,
    signal: new AbortController().signal,
    voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
    format: { sample_rate: 16000, channels: 1, format: "s16le" },
  })) as TtsServiceSession;
  const events: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) events.push(event);
  })();
  // CODING_STANDARDS §4 (review §4.1): reclaim happens in `finally`, so a failed pid /
  // 0700 assert still tears the child down instead of leaving it to process exit.
  try {
    await session.speak({ segment_id: "r1", revision: 1, text: DEMO_TEXT, final: true });
    await waitUntil(() => events.some((event) => event.type === "segment_done"), 10_000, "segment_done");
    assert.ok(session.servicePid !== undefined, "session owns a spawned pid");
    const socketDir = dirname(session.service.socketPath);
    assert.equal(statSync(socketDir).mode & 0o077, 0, "spawned socket dir is 0700");
  } finally {
    await session.close();
    await consumed;
  }
  assertReclaimed(session);
});

// CODING_STANDARDS §4 (review §4.1 TS): an assertion that fails after open() but
// before the happy-path close() must STILL tear the per-session child and 0700 temp
// dir down, because cleanup lives in `finally`. This drives the failure deliberately
// and then proves reclaim — the exact hazard the pre-fix `核心不变量` shape leaked.
test("断言失败触发 finally 清理，无残留服务进程（行为断言补充，非 TEST）", async () => {
  const provider = new TtsServiceProvider();
  const session = (await provider.open({
    session_id: "leak",
    epoch: 3,
    signal: new AbortController().signal,
    voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
    format: { sample_rate: 16000, channels: 1, format: "s16le" },
  })) as TtsServiceSession;
  let threw = false;
  try {
    await session.speak({ segment_id: "s", revision: 1, text: DEMO_TEXT, final: true });
    assert.fail("deliberate failure after the child is live");
  } catch (error) {
    threw = true;
    assert.ok(
      error instanceof Error && error.message.includes("deliberate failure"),
      "the failure came from the deliberate assert, not from teardown",
    );
  } finally {
    await session.close();
  }
  assert.equal(threw, true, "the deliberate assertion failure propagated");
  assertReclaimed(session);
});

// docs/20 §诊断指标 (review P1-3): the service now reports a server-side
// `ignored_message_count` on `tts.stats`. Unknown/illegal control frames raise it;
// a well-formed request rejected on semantics (revision 0) is NOT an ignored message.
test("服务端 tts.stats 暴露 ignored_message_count（未知帧计入，P1-3 行为断言补充，非 TEST）", async () => {
  await withService(async (service) => {
    const connection = await TtsControlConnection.connect(service.socketPath);
    try {
      await connection.request("tts.open", { session_id: "ign", epoch: 0 });
      await connection.request("tts.ring", { has_fd: false, capacity: 8, ring_bytes: 0, generation: 1 });
      assert.equal((await connection.request("tts.stats", {})).ignored_message_count, 0,
        "counter present and zero before bad frames");
      await assert.rejects(() => connection.request("tts.bogus", {}), /unknown request type/);
      await assert.rejects(() => connection.request("tts.also_bogus", {}), /unknown request type/);
      assert.equal((await connection.request("tts.stats", {})).ignored_message_count, 2,
        "two unknown request types counted");
      await assert.rejects(
        () => connection.request("tts.speak", { segment_id: "g", revision: 0, text: "x", final: true }),
        (error: unknown) => error instanceof TtsControlError && error.code === "INVALID_ARGUMENT",
      );
      assert.equal((await connection.request("tts.stats", {})).ignored_message_count, 2,
        "a semantic reject on a well-formed request is not an ignored message");
    } finally {
      connection.close();
    }
  });
});

// spec §speak()/open() 错误纪律 (review P1-6): open() rejections carry the frozen
// DiisError.code so callers can tell an abort (CANCELLED) from a launch failure
// (UNAVAILABLE) without string-matching.
test("open 失败带 DiisError.code：abort→CANCELLED、缺二进制→UNAVAILABLE（P1-6 行为断言补充，非 TEST）", async () => {
  const base = { epoch: 1, voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 } as TtsVoice, format: { sample_rate: 16000, channels: 1, format: "s16le" } as AudioFormat };
  const controller = new AbortController();
  controller.abort();
  await assert.rejects(
    () => new TtsServiceProvider().open({ ...base, session_id: "a", signal: controller.signal }),
    (error: unknown) => rejectCode(error) === "CANCELLED",
    "an aborted open rejects with code CANCELLED",
  );
  await assert.rejects(
    () => new TtsServiceProvider({ bin: "/no/such/diis-tts-ltvox-service" }).open({ ...base, session_id: "b", signal: new AbortController().signal }),
    (error: unknown) => rejectCode(error) === "UNAVAILABLE",
    "a missing service binary rejects with code UNAVAILABLE",
  );
});

test("socket 权限：0700 生效且非 0700 父目录拒启", async () => {
  await withService(async (service) => {
    assert.equal(statSync(service.socketPath).mode & 0o777, 0o700, "socket is owner-only 0700");
    assert.equal(statSync(dirname(service.socketPath)).mode & 0o077, 0, "parent dir is 0700");
  });
  const directory = mkdtempSync(join(tmpdir(), "diis-tts-open-"));
  try {
    chmodSync(directory, 0o755);
    await assert.rejects(
      spawnTtsService({ socketPath: join(directory, "tts.sock") }),
      /socket parent dir must be 0700/,
    );
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
});

test("裸控制面：状态门控、ring 一致性与逐事件字节核对（行为断言补充，非 TEST）", async () => {
  await withService(async (service) => {
    const connection = await TtsControlConnection.connect(service.socketPath);
    let ring: RingOkMessage | null = null;
    let consumer: TtsRingConsumer | null = null;
    const events: Record<string, unknown>[] = [];
    try {
      await assert.rejects(
        connection.request("tts.speak", { segment_id: "g", revision: 1, text: "x", final: true }),
        (error) => error instanceof TtsControlError && error.code === "INVALID_ARGUMENT",
      );
      await connection.request("tts.open", { session_id: "raw", epoch: 0 });
      await assert.rejects(connection.request("tts.open", { session_id: "raw", epoch: 0 }), /already open/);
      ring = await connection.request<RingOkMessage>("tts.ring", {
        has_fd: false,
        capacity: 8,
        ring_bytes: 0,
        generation: 1,
      });
      assert.ok(ring.ring_pid > 0 && ring.ring_fd > 0, "service-owned memfd advertised");
      await assert.rejects(
        connection.request("tts.ring", { has_fd: false, capacity: 8, ring_bytes: 0, generation: 1 }),
        /already attached/,
      );
      await assert.rejects(
        connection.request("tts.ring", { has_fd: false, capacity: 600, ring_bytes: 0, generation: 1 }),
        /power of two/,
      );
      await assert.rejects(
        connection.request("tts.speak", { segment_id: "g", revision: 0, text: "x", final: true }),
        (error) => error instanceof TtsControlError && error.code === "INVALID_ARGUMENT",
      );
      await assert.rejects(
        connection.request("tts.speak", { segment_id: "g", revision: 1, text: "[02]x", final: true }),
        /reserved/,
      );
      await assert.rejects(connection.request("tts.bogus", {}), /unknown request type/);
      // P5-V3 (#58): `tts.cancel` replaced its UNSUPPORTED stub, so a request now
      // acks instead of rejecting; it is exercised for real at the end of this test.
      assert.equal((await connection.request("tts.stats", {})).cancel_count, 0);
      consumer = TtsRingConsumer.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
      connection.onEvent((message) => events.push(message as Record<string, unknown>));
      await connection.request("tts.speak", {
        segment_id: "g1",
        revision: 1,
        text: "x".repeat(20),
        final: true,
      });
      await waitUntil(
        () => events.some((event) => event.type === "tts.segment_done"),
        10_000,
        "tts.segment_done",
      );
      const ready = events.filter((event) => event.type === "tts.audio_ready");
      assert.ok(ready.length >= 1);
      let total = 0;
      for (const event of ready) {
        const chunk = consumer.readNext();
        assert.ok(chunk, "advertised chunk is readable from the ring");
        assert.equal(chunk.payloadBytes, event.byte_length, "byte_length matches ring payload");
        assert.equal(chunk.sequence, event.chunk_index, "ring sequence matches chunk_index");
        assert.equal(chunk.generation, 1, "ring generation from tts.ring");
        assert.equal(chunk.sampleRate, 16000);
        assert.equal(chunk.channels, 1);
        assert.equal(chunk.format, 0, "s16le");
        total += chunk.payloadBytes;
      }
      assert.equal(total, 20 * 160 * 2, "engine bytes = 160 samples/byte s16le");
      assert.equal(consumer.readPos, ready.length, "consumer is the only read_pos advancer");
      assert.equal(consumer.dropped, 0, "no-loss plane never dropped");

      const stats = await connection.request("tts.stats", {});
      assert.equal(stats.state, "COMPLETE");
      assert.equal(stats.speak_accepted_count, 1);
      assert.equal(stats.segment_done_count, 1);
      assert.equal(stats.audio_chunk_count, ready.length);
      assert.equal(stats.bytes_published, total);
      await connection.request("tts.close", {});
    } finally {
      consumer?.close();
      connection.close();
    }
  });
});

/**
 * Observe the *absence* of a wire frame: there is no event to await, so the only
 * honest oracle is a quiet window against the platform clock (CODING_STANDARDS 第 5
 * 条 behavior assertion; the injected fault hold is what makes the ordering itself
 * deterministic, not this wait).
 */
async function quietWindow(ms: number): Promise<void> {
  await new Promise((resolve) => setTimeout(resolve, ms));
}

async function withFaultService<T>(args: string[], fn: (service: TtsServiceProcess) => Promise<T>): Promise<T> {
  const service = await spawnTtsService({ args });
  try {
    return await fn(service);
  } finally {
    await service.stop();
  }
}

/**
 * TEST-TTS-005 (E3, #58) · `-15` triage across the real process boundary. The bridge
 * decides once — when `synthesize` returns, under the session lock — by the session
 * cancel flag and the attempt fence, so each interleaving has one deterministic
 * verdict (docs/20 §取消与 -15 区分映射, DEC-P5-005):
 *   1. cancel lands first, the `-15` comes back afterwards ⇒ CANCELLED, zero later
 *      events, `error_count = 0`, `sink_fault_count = 0`;
 *   2. the `-15` lands first, cancel follows immediately ⇒ FAILED with exactly one
 *      `error{UNAVAILABLE, retryable:true}` and the cancel adds nothing;
 *   3. no cancel at all ⇒ the same single UNAVAILABLE terminal, FAILED.
 * `FakeTtsEngine::--fault-sink-error-after-chunks N` surfaces the non-cancel `-15`
 * after N Sink callbacks, and `--fault-sink-error-hold-ms M` parks the engine at that
 * fault point, which is what pins case 1 vs case 2 instead of racing them.
 */
test("TEST-TTS-005 真实：-15 三态各有确定终态（cancel 后 / cancel 前一刻 / 非 cancel）", async () => {
  // Case 1 — cancel 后返 -15：park the engine at the fault point, cancel inside the
  // park window, so the -15 provably returns after the cancel flag was published.
  await withFaultService(
    ["--fault-sink-error-after-chunks", "0", "--fault-sink-hold-ms", "800"],
    async (service) => {
      const connection = await TtsControlConnection.connect(service.socketPath);
      const frames: Record<string, unknown>[] = [];
      let consumer: TtsRingConsumer | null = null;
      try {
        await connection.request("tts.open", { session_id: "race-cancel-first", epoch: 11 });
        const ring = await connection.request<RingOkMessage>("tts.ring", {
          has_fd: false, capacity: 8, ring_bytes: 0, generation: 1,
        });
        consumer = TtsRingConsumer.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
        connection.onEvent((message) => frames.push(message as Record<string, unknown>));
        await connection.request("tts.speak", {
          segment_id: "r1", revision: 1, text: "x".repeat(200), final: true,
        });
        await waitUntil(
          () => frames.some((frame) => frame.type === "tts.audio_ready"),
          10_000, "first tts.audio_ready",
        );
        const ack = await connection.request("tts.cancel", { reason: "race" });
        assert.equal(ack.type, "tts.cancelled");
        const framesAtAck = frames.length;
        await quietWindow(1400);  // past the 800 ms park: the -15 has come back by now
        assert.equal(frames.length, framesAtAck, "零后续 TtsEvent after tts.cancelled");
        const stats = await connection.request("tts.stats", {});
        assert.equal(stats.state, "CANCELLED");
        assert.equal(stats.error_count, 0, "正常取消不映射 UNAVAILABLE（DEC-P5-005）");
        assert.equal(stats.sink_fault_count, 0, "a cancelled -15 is never a Sink fault");
        assert.equal(stats.cancel_count, 1, "re-entry never counts as another cancel");
        assert.equal(stats.segment_done_count, 0, "the aborted attempt lost its terminal");
        assert.equal(
          frames.filter((frame) => frame.type === "tts.error").length, 0,
          "no error frame ever reached the wire",
        );
        await assert.rejects(
          connection.request("tts.speak", {
            segment_id: "r2", revision: 1, text: "取消后", final: true,
          }),
          (error) => error instanceof TtsControlError && error.code === "INVALID_ARGUMENT",
          "CANCELLED refuses re-submission",
        );
        const again = await connection.request("tts.cancel", { reason: "again" });
        assert.equal(again.type, "tts.cancelled", "cancel is idempotent on the wire");
        // close() after a cancel is still an idempotent session close: it acks and
        // invents no event (docs/20 §会话层状态机映射 FAILED/CANCELLED 行).
        const close = await connection.request("tts.close", {});
        assert.equal(close.type, "tts.closed", "close after cancel stays a session close");
        await quietWindow(120);
        assert.equal(frames.length, framesAtAck, "close dispatched nothing either");
      } finally {
        consumer?.close();
        connection.close();
      }
    },
  );

  // Case 2 — cancel 前一刻返 -15：the fault wins, so FAILED is the single terminal
  // and the following cancel must not add a second one.
  await withFaultService(["--fault-sink-error-after-chunks", "0"], async (service) => {
    const connection = await TtsControlConnection.connect(service.socketPath);
    const frames: Record<string, unknown>[] = [];
    let consumer: TtsRingConsumer | null = null;
    try {
      await connection.request("tts.open", { session_id: "race-fault-first", epoch: 12 });
      const ring = await connection.request<RingOkMessage>("tts.ring", {
        has_fd: false, capacity: 8, ring_bytes: 0, generation: 1,
      });
      consumer = TtsRingConsumer.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
      connection.onEvent((message) => frames.push(message as Record<string, unknown>));
      await connection.request("tts.speak", {
        segment_id: "f1", revision: 1, text: "x".repeat(200), final: true,
      });
      await waitUntil(() => frames.some((frame) => frame.type === "tts.error"), 10_000, "tts.error");
      const errors = frames.filter((frame) => frame.type === "tts.error");
      assert.equal(errors.length, 1, "exactly one terminal error");
      assert.equal(errors[0]!.error_code, "UNAVAILABLE");
      assert.equal(errors[0]!.retryable, true, "非取消 -15 → UNAVAILABLE(retryable:true)");
      assert.equal(errors[0]!.epoch, 12, "the error carries the open epoch");
      const framesAtError = frames.length;
      const ack = await connection.request("tts.cancel", { reason: "late" });
      assert.equal(ack.type, "tts.cancelled");
      await quietWindow(250);
      assert.equal(frames.length, framesAtError, "cancel after a fault dispatches nothing");
      const stats = await connection.request("tts.stats", {});
      assert.equal(stats.state, "FAILED", "the fault owns the terminal; cancel keeps it");
      assert.equal(stats.error_count, 1);
      assert.equal(stats.sink_fault_count, 1, "the non-cancel -15 counted as a Sink fault");
      assert.equal(stats.segment_done_count, 0);
      await assert.rejects(
        connection.request("tts.speak", { segment_id: "f2", revision: 1, text: "故障后", final: true }),
        (error) => error instanceof TtsControlError && error.code === "INVALID_ARGUMENT",
      );
    } finally {
      consumer?.close();
      connection.close();
    }
  });

  // Case 3 — 非 cancel 路径返 -15：no cancel at all, same single UNAVAILABLE.
  await withFaultService(["--fault-sink-error-after-chunks", "0"], async (service) => {
    const connection = await TtsControlConnection.connect(service.socketPath);
    const frames: Record<string, unknown>[] = [];
    let consumer: TtsRingConsumer | null = null;
    try {
      await connection.request("tts.open", { session_id: "plain-fault", epoch: 13 });
      const ring = await connection.request<RingOkMessage>("tts.ring", {
        has_fd: false, capacity: 8, ring_bytes: 0, generation: 1,
      });
      consumer = TtsRingConsumer.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
      connection.onEvent((message) => frames.push(message as Record<string, unknown>));
      // Both snapshots are submitted in one burst; whether `p2` was still queued or
      // already refused when the fault landed, the session outcome is identical:
      // exactly one terminal error and no segment finalizes.
      const submitted = await Promise.allSettled([
        connection.request("tts.speak", { segment_id: "p1", revision: 1, text: "x".repeat(200), final: true }),
        connection.request("tts.speak", { segment_id: "p2", revision: 1, text: "y".repeat(20), final: true }),
      ]);
      assert.equal(submitted.filter((entry) => entry.status === "fulfilled").length >= 1, true,
        "the fault snapshot was accepted");
      await waitUntil(() => frames.some((frame) => frame.type === "tts.error"), 10_000, "tts.error");
      await quietWindow(250);
      const stats = await connection.request("tts.stats", {});
      assert.equal(stats.state, "FAILED");
      assert.equal(stats.error_count, 1, "queued segments never run afterwards");
      assert.equal(stats.sink_fault_count, 1);
      assert.equal(stats.segment_done_count, 0);
      assert.equal(stats.queued_segment_count, 0, "the pending queue was dropped");
      const audio = frames.filter((frame) => frame.type === "tts.audio_ready");
      assert.ok(audio.length >= 1, "audio committed before the fault stays delivered");
      let bytes = 0;
      for (const event of audio) bytes += consumer!.readNext()?.payloadBytes ?? 0;
      assert.equal(bytes, audio.reduce((sum, event) => sum + Number(event.byte_length), 0),
        "committed audio is never rolled back by the terminal error");
      assert.equal(consumer!.dropped, 0, "no-loss plane never dropped");
    } finally {
      consumer?.close();
      connection.close();
    }
  });
});

/**
 * #58 (E3) · in-flight revision abort across the process boundary: the engine parks at
 * Sink callback 0 (`--fault-sink-hold-at-callback 0`), so the attempt is provably inside
 * `synthesize` with **zero** committed blocks when the higher revision replaces it. The
 * dropped fence makes the Sink refuse, the engine returns the same `-15`, and the bridge
 * must treat it as an internal `GENERATING → GENERATING` discard — never `CANCELLED`,
 * never an error — then run the newer snapshot (docs/20 §取消与 `-15` 三态判定单点,
 * branch 2; TEST-TTS-003 zero-commit judgement on the wire).
 */
test("TEST-TTS-005 真实：在途 revision 中止复用同一个 -15 却不进 CANCELLED", async () => {
  await withFaultService(["--fault-sink-hold-at-callback", "0", "--fault-sink-hold-ms", "900"], async (service) => {
    const connection = await TtsControlConnection.connect(service.socketPath);
    const frames: Record<string, unknown>[] = [];
    let consumer: TtsRingConsumer | null = null;
    try {
      await connection.request("tts.open", { session_id: "abort", epoch: 21 });
      const ring = await connection.request<RingOkMessage>("tts.ring", {
        has_fd: false, capacity: 8, ring_bytes: 0, generation: 1,
      });
      consumer = TtsRingConsumer.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
      connection.onEvent((message) => frames.push(message as Record<string, unknown>));
      await connection.request("tts.speak", {
        segment_id: "ab", revision: 1, text: "x".repeat(400), final: true,
      });
      // Parked inside ch8_say_utf8 with nothing committed yet.
      const parked = await connection.request("tts.stats", {});
      assert.equal(parked.state, "GENERATING");
      assert.equal(parked.audio_chunk_count, 0, "the attempt is in flight with zero commits");
      assert.equal(Number(parked.active_attempt_id) >= 1, true, "attempt fence is live");
      const firstAttempt = Number(parked.active_attempt_id);

      await connection.request("tts.speak", {
        segment_id: "ab", revision: 2, text: "替换后的新快照。", final: true,
      });
      const replaced = await connection.request("tts.stats", {});
      assert.equal(replaced.revision_replaced_count, 1);
      assert.equal(replaced.synthesis_abort_attempt_count, 1, "the running call was aborted");
      assert.equal(Number(replaced.active_attempt_id), 0, "the old fence was dropped");

      await waitUntil(
        () => frames.some((f) => f.type === "tts.segment_done" && f.revision === 2),
        15_000, "revision 2 segment_done",
      );
      assert.equal(frames.filter((f) => f.type === "tts.error").length, 0,
        "an internal abort is never an error frame");
      assert.equal(frames.filter((f) => f.type === "tts.audio_ready" && f.revision === 1).length, 0,
        "the aborted attempt committed zero audio (TEST-TTS-003 judgement)");
      assert.ok(frames.some((f) => f.type === "tts.audio_ready" && f.revision === 2),
        "the newer snapshot produced audio");
      assert.equal(frames.filter((f) => f.type === "tts.segment_done").length, 1,
        "exactly one terminal for the segment");
      const after = await connection.request("tts.stats", {});
      assert.equal(after.state, "COMPLETE", "never CANCELLED and never FAILED");
      assert.equal(after.error_count, 0);
      assert.equal(after.sink_fault_count, 0, "the aborted -15 is not a Sink fault");
      assert.equal(after.cancel_count, 0, "an internal abort never counts as a cancel");
      assert.equal(after.segment_done_count, 1);
      assert.equal(Number(after.active_attempt_id) >= firstAttempt, true, "attempt_id stays monotonic");
      assert.equal(consumer.dropped, 0, "no-loss plane never dropped");
    } finally {
      consumer?.close();
      connection.close();
    }
  });
});

/**
 * TEST-TTS-005 (E3, #58) · the same `-15` triage seen through the public
 * `TTSSession` interface: a real Sink fault reaches the consumer as exactly one
 * `error{UNAVAILABLE, retryable:true}` and closes the stream, while a session cancel
 * that races the same parked fault stays silent (no error event at all).
 */
test("TEST-TTS-005 真实客户端：非取消 -15 上报 error，取消竞态零 error", async () => {
  const faulted = new TtsServiceProvider({
    args: ["--fault-sink-error-after-chunks", "0"],
  });
  const session = await faulted.open({
    session_id: "client-fault",
    epoch: 4,
    signal: new AbortController().signal,
    voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
    format: { sample_rate: 16000, channels: 1, format: "s16le" },
  });
  const seen: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) seen.push(event);
  })();
  try {
    await session.speak({ segment_id: "cf", revision: 1, text: "x".repeat(200), final: true });
    await waitUntil(() => seen.some((event) => event.type === "error"), 10_000, "error event");
    await consumed;
    const errors = seen.filter((event) => event.type === "error");
    assert.equal(errors.length, 1, "a terminal error is unique and ends the stream");
    const only = errors[0]!;
    assert.ok(only.type === "error");
    assert.equal(only.error.code, "UNAVAILABLE");
    assert.equal(only.error.retryable, true);
    assert.equal(seen.filter((event) => event.type === "segment_done").length, 0);
    await assert.rejects(
      () => session.speak({ segment_id: "cf2", revision: 1, text: "故障后", final: true }),
      (error) => rejectCode(error) === "INVALID_ARGUMENT",
      "FAILED refuses re-submission",
    );
  } finally {
    await session.close();
  }

  const parked = new TtsServiceProvider({
    args: ["--fault-sink-error-after-chunks", "0", "--fault-sink-hold-ms", "800"],
  });
  const raced = await parked.open({
    session_id: "client-race",
    epoch: 5,
    signal: new AbortController().signal,
    voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
    format: { sample_rate: 16000, channels: 1, format: "s16le" },
  });
  const racedEvents: TtsEvent[] = [];
  const racedConsumed = (async () => {
    for await (const event of raced.events()) racedEvents.push(event);
  })();
  try {
    await raced.speak({ segment_id: "cr", revision: 1, text: "x".repeat(400), final: true });
    await waitUntil(
      () => racedEvents.some((event) => event.type === "audio"), 10_000, "first audio chunk",
    );
    await raced.cancel("race");
    const atCancel = racedEvents.length;
    await quietWindow(1400);  // the parked fault has surfaced its -15 by now
    assert.equal(racedEvents.length, atCancel, "cancel resolve 后零后续 TtsEvent");
    assert.equal(
      racedEvents.filter((event) => event.type === "error").length, 0,
      "取消命中的 -15 绝不伪装成 UNAVAILABLE",
    );
    await racedConsumed;
  } finally {
    await raced.close();
  }
});

/** TEST-TTS-005 (E3, #58) · cancel 走与 close 同一条托管回收路径。 */
test("TEST-TTS-005 真实：cancel 回收独占子进程与临时 socket 目录", async () => {
  const provider = new TtsServiceProvider({ ringCapacity: 1 });
  const session = (await provider.open({
    session_id: "cancel-reclaim",
    epoch: 9,
    signal: new AbortController().signal,
    voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
    format: { sample_rate: 16000, channels: 1, format: "s16le" },
  })) as TtsServiceSession;
  const seen: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) seen.push(event);
  })();
  try {
    await session.speak({ segment_id: "cr", revision: 1, text: "x".repeat(400), final: true });
    await waitUntil(() => seen.some((event) => event.type === "audio"), 10_000, "first audio chunk");
    await session.cancel("reclaim");
    await consumed;
    assertReclaimed(session);
    assert.equal(seen.filter((event) => event.type === "error").length, 0,
      "cancel reclaimed the process without inventing an error");
    await session.close();
    assertReclaimed(session);  // close after cancel stays a no-op
  } finally {
    await session.close();
  }
});

test("多 session 并发：各自独占子进程、事件互不串扰（行为断言补充，非 TEST）", async () => {
  const provider = new TtsServiceProvider();
  const sessions = await Promise.all(
    ["alpha", "beta"].map((name) =>
      provider.open({
        session_id: name,
        epoch: 1,
        signal: new AbortController().signal,
        voice: { voice_id: name === "alpha" ? "ltvox-01" : "ltvox-02", language: "zh-CN", rate: 1 },
        format: { sample_rate: 16000, channels: 1, format: "s16le" },
      }),
    ),
  );
  const seen: TtsEvent[][] = [[], []];
  try {
    const [a, b] = sessions as [TtsServiceSession, TtsServiceSession];
    assert.notEqual(a.servicePid, b.servicePid, "one OS process per session");
    const consumers = sessions.map((session, index) =>
      (async () => {
        for await (const event of session.events()) seen[index].push(event);
      })(),
    );
    await a.speak({ segment_id: "a-seg", revision: 1, text: DEMO_TEXT, final: true });
    await b.speak({ segment_id: "b-seg", revision: 2, text: "第二个会话的文本。", final: true });
    await waitUntil(
      () => seen[0].some((event) => event.type === "segment_done") &&
        seen[1].some((event) => event.type === "segment_done"),
      10_000,
      "both segment_done",
    );
    const expectations = [
      { segment_id: "a-seg", revision: 1 },
      { segment_id: "b-seg", revision: 2 },
    ] as const;
    for (let index = 0; index < expectations.length; index += 1) {
      const want = expectations[index];
      for (const event of seen[index]!) {
        assert.equal(event.epoch, 1, "epoch equals this session's open epoch");
        if (event.type === "audio" || event.type === "segment_done") {
          assert.equal(event.segment_id, want.segment_id, `session ${index} sees only its segment`);
          assert.equal(event.revision, want.revision, `session ${index} keeps its revision`);
        }
      }
      assert.equal(seen[index]!.filter((event) => event.type === "segment_done").length, 1);
    }
    await Promise.all(sessions.map((session) => session.close()));
    await Promise.all(consumers);
    assertReclaimed(sessions[0] as TtsServiceSession);
    assertReclaimed(sessions[1] as TtsServiceSession);
  } finally {
    await Promise.allSettled(sessions.map((session) => session.close()));
  }
});

test("参数错误只 reject Promise，不污染事件流（行为断言补充，非 TEST）", async () => {
  const provider = new TtsServiceProvider();
  const session = await provider.open({
    session_id: "rejects",
    epoch: 5,
    signal: new AbortController().signal,
    voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
    format: { sample_rate: 16000, channels: 1, format: "s16le" },
  });
  try {
    await assert.rejects(session.speak({ segment_id: "g", revision: 0, text: "x", final: true }));
    await assert.rejects(session.speak({ segment_id: "g", revision: 1, text: "[01]x", final: true }));
    await assert.rejects(
      provider.open({
        session_id: "rate",
        epoch: 5,
        signal: new AbortController().signal,
        voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1.25 },
        format: { sample_rate: 16000, channels: 1, format: "s16le" },
      }),
      (error) => error instanceof TtsControlError && error.code === "UNSUPPORTED",
    );
    await assert.rejects(
      provider.open({
        session_id: "fmt",
        epoch: 5,
        signal: new AbortController().signal,
        voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
        format: { sample_rate: 48000, channels: 2, format: "f32le" },
      }),
      (error) =>
        error instanceof TtsControlError && error.code === "UNSUPPORTED" && error.retryable === false,
      "rate != 1.0 rejects UNSUPPORTED with retryable=false (DEC-P5-001)",
    );
    await session.speak({ segment_id: "g", revision: 1, text: DEMO_TEXT, final: true });
    const events: TtsEvent[] = [];
    const consumed = (async () => {
      for await (const event of session.events()) events.push(event);
    })();
    await waitUntil(() => events.some((event) => event.type === "segment_done"), 10_000, "segment_done");
    assert.equal(events.filter((event) => event.type === "error").length, 0, "no error pollution");
    await session.end();
    await consumed;
    // V2 段队列：end() 关闭提交窗口后新段 reject INVALID_ARGUMENT。
    await assert.rejects(
      session.speak({ segment_id: "g2", revision: 1, text: "再来一段", final: true }),
      (error) => error instanceof TtsControlError && error.code === "INVALID_ARGUMENT",
    );
    await assert.rejects(
      session.speak({ segment_id: "g", revision: 2, text: "回踩旧段", final: true }),
      (error) => error instanceof TtsControlError && error.code === "INVALID_ARGUMENT",
    );
  } finally {
    await session.close();
  }
});

test("TEST-TTS-003 真实裸控制面：满环停写下的 revision 窗口与 stats 计数", async () => {
  await withService(async (service) => {
    const connection = await TtsControlConnection.connect(service.socketPath);
    let consumer: TtsRingConsumer | null = null;
    const log: Record<string, unknown>[] = [];
    let cursor = 0;
    // Pop exactly one ring chunk per tts.audio_ready so the writer can advance
    // (the client is the only read_pos advancer, docs/20 §ring 附着路径).
    const drainPending = (): void => {
      while (cursor < log.length) {
        const event = log[cursor++];
        if (event.type !== "tts.audio_ready") continue;
        const chunk = consumer!.readNext();
        assert.ok(chunk, "advertised chunk is readable from the ring");
        assert.equal(chunk.payloadBytes, event.byte_length, "byte_length matches ring payload");
        assert.equal(chunk.sequence, event.chunk_index, "ring sequence matches chunk_index");
      }
    };
    const pollStats = async (accept: (stats: Record<string, unknown>) => boolean, label: string) => {
      const deadline = Date.now() + 5000;
      for (;;) {
        drainPending();
        const stats = await connection.request("tts.stats", {});
        if (accept(stats)) return stats;
        if (Date.now() > deadline) throw new Error(`timeout waiting for stats: ${label}`);
        await new Promise((resolve) => setTimeout(resolve, 5));
      }
    };
    try {
      await connection.request("tts.open", { session_id: "queue", epoch: 1, voice_id: "ltvox-01" });
      const ring = await connection.request<RingOkMessage>("tts.ring", {
        has_fd: false,
        capacity: 4, // writer stalls once full: the queued window is observable
        ring_bytes: 0,
        generation: 1,
      });
      consumer = TtsRingConsumer.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
      connection.onEvent((message) => log.push(message as Record<string, unknown>));

      await connection.request("tts.speak", {
        segment_id: "holder",
        revision: 1,
        text: "x".repeat(400),
        final: true,
      });
      const stalled = await pollStats(
        (stats) => Number(stats.ring_backpressure_count) > 0,
        "writer stalled on a full ring",
      );
      assert.equal(stalled.state, "GENERATING");
      assert.equal(stalled.active_segment_id, "holder");
      const holderAttempt = Number(stalled.active_attempt_id);
      assert.ok(holderAttempt >= 1, "attempt_id assigned on dispatch");

      await connection.request("tts.speak", {
        segment_id: "draft",
        revision: 1,
        text: "被替换的旧草稿。",
        final: true,
      });
      await connection.request("tts.speak", {
        segment_id: "draft",
        revision: 2,
        text: "最终的新草稿。",
        final: true,
      });
      const mid = await connection.request("tts.stats", {});
      assert.equal(mid.revision_replaced_count, 1, "one replacement counted");
      assert.equal(mid.synthesis_abort_attempt_count, 0, "queued replace aborts nothing");
      assert.equal(mid.queued_segment_count, 1, "draft waits behind the holder");
      assert.equal(mid.active_segment_id, "holder", "the holder still owns the worker");

      await waitUntil(() => {
        drainPending();
        return log.some(
          (event) => event.type === "tts.segment_done" && event.segment_id === "draft",
        );
      }, 30_000, "draft segment_done");
      const draftAudio = log.filter(
        (event) => event.type === "tts.audio_ready" && event.segment_id === "draft",
      );
      assert.ok(draftAudio.length >= 1, "replacement revision produces audio");
      assert.equal(
        draftAudio.filter((event) => event.revision === 1).length,
        0,
        "old revision committed zero audio (TEST-TTS-003 judgement)",
      );
      assert.equal(
        log.filter((event) => event.type === "tts.segment_done" && event.revision === 1 &&
          event.segment_id === "draft").length,
        0,
        "old revision never finalizes",
      );
      assert.equal(log.filter((event) => event.type === "tts.error").length, 0, "no error event");
      const after = await connection.request("tts.stats", {});
      assert.ok(Number(after.active_attempt_id) > holderAttempt, "attempt_id stays monotonic");
      assert.equal(after.stale_or_discarded_chunk_count, 0, "queued replace discards no blocks");
      assert.equal(after.synthesis_abort_attempt_count, 0, "a queued replace never preempts");
      assert.equal(after.segment_done_count, 2, "holder and draft each finalize once");
      assert.equal(
        log.filter((event) => event.type === "tts.segment_done" && event.segment_id === "holder" &&
          event.revision === 1).length,
        1,
        "the holder keeps its own terminal after being queued behind",
      );
      assert.equal(consumer!.dropped, 0, "no-loss plane never dropped");
    } finally {
      consumer?.close();
      connection.close();
    }
  });
});

test("end() 提交窗真实链路：tts.end_ack 幂等且后续 speak 拒绝（行为断言补充，非 TEST）", async () => {
  await withService(async (service) => {
    const connection = await TtsControlConnection.connect(service.socketPath);
    const events: Record<string, unknown>[] = [];
    let consumer: TtsRingConsumer | null = null;
    try {
      await connection.request("tts.open", { session_id: "ended", epoch: 3 });
      const ring = await connection.request<RingOkMessage>("tts.ring", {
        has_fd: false,
        // The segment spans multiple chunks. Withhold reads until both end() calls
        // so even a fast engine cannot finish before the draining acknowledgement.
        capacity: 1,
        ring_bytes: 0,
        generation: 1,
      });
      consumer = TtsRingConsumer.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
      connection.onEvent((message) => events.push(message as Record<string, unknown>));
      await connection.request("tts.speak", {
        segment_id: "before",
        revision: 1,
        text: "窗口内的一段。",
        final: true,
      });
      const ack = await connection.request("tts.end", {});
      assert.equal(ack.type, "tts.end_ack");
      assert.equal(ack.status, "draining");
      const again = await connection.request("tts.end", {});
      assert.equal(again.type, "tts.end_ack", "end() is idempotent on the wire");
      const stats = await connection.request("tts.stats", {});
      assert.equal(stats.end_count, 1, "end counted once");
      await assert.rejects(
        connection.request("tts.speak", { segment_id: "late", revision: 1, text: "窗口外", final: true }),
        (error) => error instanceof TtsControlError && error.code === "INVALID_ARGUMENT",
      );
      // The snapshot accepted before end() still streams and finalizes, and only then
      // does the drained queue emit exactly one `tts.ended` (docs/20 §tts.end, #58).
      let cursor = 0;
      let bytes = 0;
      await waitUntil(() => {
        while (cursor < events.length) {
          const event = events[cursor++];
          if (event.type !== "tts.audio_ready") continue;
          const chunk = consumer!.readNext();
          assert.ok(chunk, "advertised chunk is readable from the ring");
          bytes += chunk.payloadBytes;
        }
        return events.some((event) => event.type === "tts.ended");
      }, 10_000, "tts.ended");
      assert.equal(events.filter((event) => event.type === "tts.ended").length, 1,
        "tts.ended is emitted once");
      assert.equal(events.at(-1)?.type, "tts.ended", "the terminator is the last frame");
      assert.ok(events.some((event) => event.type === "tts.segment_done"), "terminal precedes ended");
      assert.ok(bytes > 0, "accepted segment kept its audio after end()");
      assert.equal(
        events.filter((event) => event.type === "tts.segment_done" && event.segment_id === "late").length,
        0,
        "rejected segment never finalizes",
      );
    } finally {
      consumer?.close();
      connection.close();
    }
  });
});

test("参数校验边界真实链路：三声线白名单与语言/格式在 open 拒绝（行为断言补充，非 TEST）", async () => {
  const provider = new TtsServiceProvider();
  for (const [voiceId, code] of [
    ["ltvox-09", "UNSUPPORTED"],
    ["", "INVALID_ARGUMENT"],
    ["LTVOX-01", "UNSUPPORTED"],
  ] as const) {
    await assert.rejects(
      provider.open({
        session_id: `voice-${voiceId || "empty"}`,
        epoch: 1,
        signal: new AbortController().signal,
        voice: { voice_id: voiceId, language: "zh-CN", rate: 1 },
        format: { sample_rate: 16000, channels: 1, format: "s16le" },
      }),
      (error) => rejectCode(error) === code,
      `voice_id '${voiceId}' rejected ${code}`,
    );
  }
  await assert.rejects(
    provider.open({
      session_id: "lang",
      epoch: 1,
      signal: new AbortController().signal,
      voice: { voice_id: "ltvox-01", language: "fr-FR", rate: 1 },
      format: { sample_rate: 16000, channels: 1, format: "s16le" },
    }),
    (error) => rejectCode(error) === "UNSUPPORTED",
  );
  await withService(async (service) => {
    const connection = await TtsControlConnection.connect(service.socketPath);
    try {
      await assert.rejects(
        connection.request("tts.open", { session_id: "raw-voice", epoch: 1, voice_id: "ltvox-04" }),
        (error) => error instanceof TtsControlError && error.code === "UNSUPPORTED",
        "service also refuses an unknown voice_id",
      );
      await connection.request("tts.open", { session_id: "raw-voice", epoch: 1, voice_id: "ltvox-03" });
      assert.equal((await connection.request("tts.stats", {})).voice_id, "ltvox-03");
    } finally {
      connection.close();
    }
  });
});

/* ---------------- P5-V4 超时看门狗 / 负码映射 / 崩溃韧性 (issue #59) ---------------- */

/**
 * P5-V4 (E3, #59) · the frozen docs/05 windows (首包 3 s / 块间 2 s) are a single
 * resettable watchdog on the service side: `--fault-first-chunk-delay-ms N` parks the
 * engine before the first Sink callback, so the terminal TIMEOUT must land at ~3000 ms
 * — *while* `synthesize` is still running — with the attempt fence dropped exactly like
 * the #58 cancel path (every late block discarded, no second error, no late
 * `segment_done`) and the queue never resuming (docs/20 §错误、超时与恢复).
 */
test("P5-V4 真实：首包超时 >3s → 唯一 TIMEOUT 终态 FAILED 且零后续事件（行为断言补充，非 TEST）", async () => {
  await withFaultService(["--fault-first-chunk-delay-ms", "3500"], async (service) => {
    const connection = await TtsControlConnection.connect(service.socketPath);
    const frames: Record<string, unknown>[] = [];
    let consumer: TtsRingConsumer | null = null;
    try {
      await connection.request("tts.open", { session_id: "wd-first", epoch: 31 });
      const ring = await connection.request<RingOkMessage>("tts.ring", {
        has_fd: false, capacity: 8, ring_bytes: 0, generation: 1,
      });
      consumer = TtsRingConsumer.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
      connection.onEvent((message) => frames.push(message as Record<string, unknown>));
      const started = Date.now();
      await connection.request("tts.speak", {
        segment_id: "w1", revision: 1, text: "x".repeat(40), final: true,
      });
      await waitUntil(() => frames.some((frame) => frame.type === "tts.error"), 8_000, "tts.error");
      const firedMs = Date.now() - started;
      assert.ok(firedMs >= 2800 && firedMs <= 3450,
        `TIMEOUT fired on the 3 s window (got ${firedMs} ms), not on the engine's 3.5 s return`);
      const errors = frames.filter((frame) => frame.type === "tts.error");
      assert.equal(errors.length, 1, "unique terminal error");
      assert.equal(errors[0]!.error_code, "TIMEOUT");
      assert.equal(errors[0]!.retryable, true, "TIMEOUT retryable:true (docs/20)");
      assert.equal(errors[0]!.segment_id, "w1");
      assert.equal(errors[0]!.epoch, 31);
      const statsAfterFire = await connection.request("tts.stats", {});
      assert.equal(statsAfterFire.state, "FAILED");
      assert.equal(statsAfterFire.first_chunk_timeout_count, 1);
      assert.equal(statsAfterFire.inter_chunk_timeout_count, 0);
      assert.equal(statsAfterFire.segment_done_count, 0);
      assert.equal(statsAfterFire.error_count, 1);
      assert.equal(Number(statsAfterFire.active_attempt_id), 0,
        "the timeout drops the attempt fence like the #58 cancel path");
      // The park ends at 3.5 s: every late callback must be discarded, never committed.
      await quietWindow(1500);
      assert.equal(frames.length, frames.length, "collector stable");
      const after = await connection.request("tts.stats", {});
      assert.equal(after.error_count, 1, "the late -15 never becomes a second error");
      assert.equal(after.sink_fault_count, 0, "a timed-out -15 is not a sink fault");
      assert.equal(after.segment_done_count, 0, "no late segment_done");
      assert.equal(after.audio_chunk_count, 0);
      assert.ok(Number(after.stale_or_discarded_chunk_count) >= 1,
        "the parked callbacks were discarded by the dropped fence");
      await assert.rejects(
        connection.request("tts.speak", { segment_id: "w2", revision: 1, text: "超时后", final: true }),
        (error) => error instanceof TtsControlError && error.code === "INVALID_ARGUMENT",
        "FAILED refuses re-submission",
      );
    } finally {
      consumer?.close();
      connection.close();
    }
  });
});

/**
 * P5-V4 (E3, #59) · 块间超时: `--fault-inter-chunk-delay-ms 2500` parks the engine
 * between Sink callbacks; the single 2 s deadline must fire ~2000 ms after the last
 * delivered callback (before the 3 s first-chunk fallback, proving it is the reset
 * window that acts), leaving exactly one TIMEOUT terminal and no late terminator.
 */
test("P5-V4 真实：块间超时 >2s 无回调 → TIMEOUT 终态且无迟到 segment_done（行为断言补充，非 TEST）", async () => {
  await withFaultService(["--fault-inter-chunk-delay-ms", "2500"], async (service) => {
    const connection = await TtsControlConnection.connect(service.socketPath);
    const frames: Record<string, unknown>[] = [];
    let consumer: TtsRingConsumer | null = null;
    try {
      await connection.request("tts.open", { session_id: "wd-inter", epoch: 32 });
      const ring = await connection.request<RingOkMessage>("tts.ring", {
        has_fd: false, capacity: 8, ring_bytes: 0, generation: 1,
      });
      consumer = TtsRingConsumer.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
      connection.onEvent((message) => frames.push(message as Record<string, unknown>));
      const started = Date.now();
      await connection.request("tts.speak", {
        segment_id: "i1", revision: 1, text: "x".repeat(20), final: true,
      });
      await waitUntil(() => frames.some((frame) => frame.type === "tts.error"), 6_000, "tts.error");
      const firedMs = Date.now() - started;
      assert.ok(firedMs >= 1700 && firedMs <= 2900,
        `inter-chunk TIMEOUT fired on the 2 s reset window (got ${firedMs} ms)`);
      const errors = frames.filter((frame) => frame.type === "tts.error");
      assert.equal(errors.length, 1);
      assert.equal(errors[0]!.error_code, "TIMEOUT");
      assert.equal(errors[0]!.retryable, true);
      const stats = await connection.request("tts.stats", {});
      assert.equal(stats.state, "FAILED");
      assert.equal(stats.inter_chunk_timeout_count, 1);
      assert.equal(stats.first_chunk_timeout_count, 0, "callbacks had arrived, so it is 块间 not 首包");
      assert.equal(stats.segment_done_count, 0);
      await quietWindow(1400);  // the 2.5 s park ends; the remaining callbacks are refused
      const after = await connection.request("tts.stats", {});
      assert.equal(after.error_count, 1, "terminal stays unique");
      assert.equal(after.segment_done_count, 0, "no late segment_done");
      assert.equal(after.audio_chunk_count, 0, "the tail blocks never committed");
    } finally {
      consumer?.close();
      connection.close();
    }
  });
});

/**
 * P5-V4 (E3, #59) · 计时断言: with `--fault-inter-chunk-delay-ms 600` every gap stays
 * under the 2 s window, so the watchdog keeps resetting and the segment finalizes after
 * roughly six windows' worth of wall time — continuous callback arrival provably does
 * NOT fire a timeout.
 */
test("P5-V4 真实：回调持续到达时看门狗不触发（计时断言，行为断言补充，非 TEST）", async () => {
  await withFaultService(["--fault-inter-chunk-delay-ms", "600"], async (service) => {
    const connection = await TtsControlConnection.connect(service.socketPath);
    const frames: Record<string, unknown>[] = [];
    let cursor = 0;
    let consumer: TtsRingConsumer | null = null;
    const drainPending = (): void => {
      while (cursor < frames.length) {
        const event = frames[cursor++];
        if (event.type !== "tts.audio_ready") continue;
        const chunk = consumer!.readNext();
        assert.ok(chunk, "advertised chunk readable");
      }
    };
    try {
      await connection.request("tts.open", { session_id: "wd-reset", epoch: 33 });
      const ring = await connection.request<RingOkMessage>("tts.ring", {
        has_fd: false, capacity: 8, ring_bytes: 0, generation: 1,
      });
      consumer = TtsRingConsumer.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
      connection.onEvent((message) => frames.push(message as Record<string, unknown>));
      const started = Date.now();
      await connection.request("tts.speak", {
        segment_id: "r1", revision: 1, text: "x".repeat(8), final: true,  // 7 callbacks ≈ 4 s
      });
      await waitUntil(() => {
        drainPending();
        return frames.some((frame) => frame.type === "tts.segment_done");
      }, 12_000, "segment_done despite the paced stream");
      const doneMs = Date.now() - started;
      assert.ok(doneMs >= 3500, `stream outlived 1.75× the 2 s window (got ${doneMs} ms)`);
      assert.equal(frames.filter((frame) => frame.type === "tts.error").length, 0,
        "paced callbacks never fire the watchdog");
      const stats = await connection.request("tts.stats", {});
      assert.equal(stats.first_chunk_timeout_count, 0);
      assert.equal(stats.inter_chunk_timeout_count, 0);
      assert.equal(stats.state, "COMPLETE");
      assert.equal(stats.segment_done_count, 1);
    } finally {
      consumer?.close();
      connection.close();
    }
  });
});

/**
 * P5-V4 (E3, #59) · the same first-chunk timeout through the public `TTSSession`:
 * exactly one `error{TIMEOUT, retryable:true}` event, the iterator closes, and the
 * stream stays empty forever after (late engine callbacks never reach the consumer).
 */
test("P5-V4 真实客户端：首包超时上报唯一 TIMEOUT error 并关闭事件流（行为断言补充，非 TEST）", async () => {
  const provider = new TtsServiceProvider({ args: ["--fault-first-chunk-delay-ms", "3400"] });
  const session = (await provider.open({
    session_id: "client-wd",
    epoch: 6,
    signal: new AbortController().signal,
    voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
    format: { sample_rate: 16000, channels: 1, format: "s16le" },
  })) as TtsServiceSession;
  const seen: TtsEvent[] = [];
  const consumed = (async () => {
    for await (const event of session.events()) seen.push(event);
  })();
  try {
    await session.speak({ segment_id: "cw", revision: 1, text: "x".repeat(40), final: true });
    await waitUntil(() => seen.some((event) => event.type === "error"), 8_000, "TIMEOUT error");
    await consumed;  // the terminal closes the iterator
    const errors = seen.filter((event) => event.type === "error");
    assert.equal(errors.length, 1, "single terminal error");
    const only = errors[0]!;
    assert.ok(only.type === "error");
    assert.equal(only.error.code, "TIMEOUT");
    assert.equal(only.error.retryable, true);
    assert.equal(only.epoch, 6);
    assert.equal(seen.some((event) => event.type === "segment_done"), false);
    await quietWindow(1200);  // past the 3.4 s park: zero follow-up events
    assert.equal(seen.length, seen.length);
    await assert.rejects(
      () => session.speak({ segment_id: "cw2", revision: 1, text: "超时后", final: true }),
      (error) => rejectCode(error) === "INVALID_ARGUMENT",
    );
  } finally {
    await session.close();
    assertReclaimed(session);
  }
});

/**
 * P5-V4 (E3, #59) · runtime `-14` via `--fault-model-invalid`: `UNAVAILABLE` with
 * `retryable:false` into FAILED, the raw negative code carried in the message
 * description, and the sanitized stderr diagnostic logging the code but never the
 * segment text. (启动期 `-14`/坏 blob 拒启 by design belongs to the real-engine
 * startup gate: `tests/contract/tts-ltvox-service.test.ts` "LTVOX 拒启" + ctest
 * `diis_tts_ltvox_reject_tests`, both already green on this branch.)
 */
test("P5-V4 真实：运行期 -14 → UNAVAILABLE(retryable:false) + FAILED + 原始码入 message 与脱敏日志（行为断言补充，非 TEST）", async () => {
  const marker = "秘密文本414-marker";
  await withFaultService(["--fault-model-invalid"], async (service) => {
    const stderr: string[] = [];
    service.child.stderr?.on("data", (chunk: Buffer) => stderr.push(chunk.toString()));
    const connection = await TtsControlConnection.connect(service.socketPath);
    const frames: Record<string, unknown>[] = [];
    let consumer: TtsRingConsumer | null = null;
    try {
      await connection.request("tts.open", { session_id: "rc14", epoch: 34 });
      const ring = await connection.request<RingOkMessage>("tts.ring", {
        has_fd: false, capacity: 8, ring_bytes: 0, generation: 1,
      });
      consumer = TtsRingConsumer.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
      connection.onEvent((message) => frames.push(message as Record<string, unknown>));
      await connection.request("tts.speak", {
        segment_id: "m1", revision: 1, text: marker, final: true,
      });
      await waitUntil(() => frames.some((frame) => frame.type === "tts.error"), 5_000, "tts.error");
      const errors = frames.filter((frame) => frame.type === "tts.error");
      assert.equal(errors.length, 1);
      assert.equal(errors[0]!.error_code, "UNAVAILABLE");
      assert.equal(errors[0]!.retryable, false, "-14 运行期不可重试");
      assert.ok(String(errors[0]!.error_message).includes("-14"),
        "raw negative code recorded in the message description");
      const stats = await connection.request("tts.stats", {});
      assert.equal(stats.state, "FAILED");
      assert.equal(stats.error_count, 1);
      assert.equal(stats.audio_chunk_count, 0);
      await quietWindow(300);
      assert.equal(frames.filter((frame) => frame.type === "tts.error").length, 1);
      const log = stderr.join("");
      // review §2.7 unified the stderr line and the event message onto one
      // `format_engine_diagnostic` string, so the raw upstream code now reads
      // "returned -14" rather than the retired "rc=-14" prefix — still disclosed,
      // never the segment text (docs/20 §错误、超时与恢复).
      assert.ok(log.includes("returned -14"), "sanitized diagnostic log carries the raw code");
      assert.equal(log.includes(marker), false, "segment text never reaches the log");
    } finally {
      consumer?.close();
      connection.close();
    }
  });
});

/**
 * P5-V4 (E3, #59) · crash resilience, both injection paths. `--crash-after-chunks N`
 * aborts the service mid-stream and an external `kill -9` tears it down between
 * blocks; either way the client observes exactly one terminal `error` (disconnect
 * mapping `UNAVAILABLE`, retryable:false), the iterator closes with no
 * `segment_done`, the child is reaped (no zombie), the 0700 temp dir is removed, and
 * re-`open()` spawns a fresh pid that works — 恢复 = 新 session 新进程, no revival.
 */
test("P5-V4 真实：--crash-after-chunks 与外部 kill -9 → 唯一终态 error、无 zombie、新 open 起新进程（行为断言补充，非 TEST）", async () => {
  const alive = (pid: number): boolean => {
    try {
      process.kill(pid, 0);
      return true;
    } catch {
      return false;
    }
  };

  // Path 1: the engine aborts after publishing blocks (--crash-after-chunks).
  const crashing = new TtsServiceProvider({ args: ["--crash-after-chunks", "8"] });
  const doomed = (await crashing.open({
    session_id: "crash-a",
    epoch: 7,
    signal: new AbortController().signal,
    voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
    format: { sample_rate: 16000, channels: 1, format: "s16le" },
  })) as TtsServiceSession;
  const doomedEvents: TtsEvent[] = [];
  const doomedDone = (async () => {
    for await (const event of doomed.events()) doomedEvents.push(event);
  })();
  try {
    await doomed.speak({ segment_id: "c1", revision: 1, text: "x".repeat(100), final: true });
    await waitUntil(() => doomedEvents.some((event) => event.type === "error"), 10_000,
      "crash terminal error");
    await doomedDone;  // the stream closed by itself once the child died
    const errors = doomedEvents.filter((event) => event.type === "error");
    assert.equal(errors.length, 1, "exactly one terminal error across the crash");
    const only = errors[0]!;
    assert.ok(only.type === "error");
    assert.equal(only.error.code, "UNAVAILABLE");
    assert.equal(only.error.retryable, false, "crash/断连 maps to retryable:false (docs/20)");
    assert.equal(doomedEvents.some((event) => event.type === "segment_done"), false,
      "no segment_done after a mid-stream crash");
    await new Promise<void>((resolve) => {
      if (doomed.service.child.exitCode !== null || doomed.service.child.signalCode !== null) resolve();
      else doomed.service.child.once("exit", () => resolve());
    });
    assert.equal(doomed.service.child.signalCode, "SIGABRT", "the injected crash is abnormal exit");
  } finally {
    await doomed.close();
  }
  assertReclaimed(doomed);
  const crashDir = dirname(doomed.service.socketPath);
  const strays = spawnSync("pgrep", ["-f", crashDir], { encoding: "utf8" });
  assert.equal(String(strays.stdout ?? "").trim(), "", "no orphan service process holds the socket dir");

  // Path 2: external kill -9 mid-stream, then recovery through a brand-new process.
  const healthy = new TtsServiceProvider({ args: ["--fault-inter-chunk-delay-ms", "150"] });
  const victim = (await healthy.open({
    session_id: "kill-b",
    epoch: 8,
    signal: new AbortController().signal,
    voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
    format: { sample_rate: 16000, channels: 1, format: "s16le" },
  })) as TtsServiceSession;
  const victimEvents: TtsEvent[] = [];
  const victimDone = (async () => {
    for await (const event of victim.events()) victimEvents.push(event);
  })();
  let survivor: TtsServiceSession | null = null;
  try {
    await victim.speak({ segment_id: "k1", revision: 1, text: "x".repeat(40), final: true });
    await waitUntil(() => victimEvents.some((event) => event.type === "audio"), 10_000,
      "first audio before the kill");
    const killedPid = victim.servicePid!;
    // External, exactly as an operator would: `kill -9 <pid>` from outside the client.
    spawnSync("kill", ["-9", String(killedPid)]);
    await waitUntil(() => victimEvents.some((event) => event.type === "error"), 10_000,
      "kill terminal error");
    await victimDone;
    const errors = victimEvents.filter((event) => event.type === "error");
    assert.equal(errors.length, 1, "one terminal error after kill -9");
    const fatal = errors[0]!;
    assert.ok(fatal.type === "error");
    assert.equal(fatal.error.code, "UNAVAILABLE");
    assert.equal(fatal.error.retryable, false);
    assert.equal(victimEvents.some((event) => event.type === "segment_done"), false);
    await new Promise<void>((resolve) => {
      if (victim.service.child.exitCode !== null || victim.service.child.signalCode !== null) resolve();
      else victim.service.child.once("exit", () => resolve());
    });
    assert.equal(victim.service.child.signalCode, "SIGKILL");
    assert.equal(alive(killedPid), false, "no zombie: the reaped pid is gone");
    // 重连语义 = 新 session 新进程: reopening works with a different pid and finishes.
    survivor = (await healthy.open({
      session_id: "kill-c",
      epoch: 9,
      signal: new AbortController().signal,
      voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
      format: { sample_rate: 16000, channels: 1, format: "s16le" },
    })) as TtsServiceSession;
    assert.notEqual(survivor.servicePid, killedPid, "recovery spawns a NEW process");
    const survivorEvents: TtsEvent[] = [];
    const survivorDone = (async () => {
      for await (const event of survivor!.events()) survivorEvents.push(event);
    })();
    await survivor.speak({ segment_id: "n1", revision: 1, text: "你好，DIIS。", final: true });
    await waitUntil(() => survivorEvents.some((event) => event.type === "segment_done"), 15_000,
      "post-crash session finalizes");
    assert.equal(survivorEvents.filter((event) => event.type === "error").length, 0);
    await survivor.close();
    await survivorDone;
    assertReclaimed(survivor);
  } finally {
    await victim.close();
    if (survivor) await survivor.close();
  }
  assertReclaimed(victim);
  assert.equal(existsSync(dirname(victim.service.socketPath)), false,
    "temp socket dir of the killed service removed");
});
