/**
 * Path B of the TTS conformance suite (issue #56): the same public assertions
 * run against TtsServiceProvider ↔ the real diis-tts-ltvox-service OS child
 * process (FakeTtsEngine, UDS control plane + memfd data plane). First time the
 * P2 contract suite passes on a real TTS client. E3 process-boundary evidence
 * only; Fake-engine results never stand in for target-device quality (E4).
 */
import test from "node:test";
import assert from "node:assert/strict";
import { chmodSync, existsSync, mkdtempSync, rmSync, statSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";

import type { ProviderCapabilities, TtsEvent } from "../../schemas/diis-v0.3.schema.ts";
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
  ttsCancellation,
  ttsCloseIdempotent,
  ttsCloseIdempotentEveryState,
  ttsEndClosesSubmitWindow,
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

test("TEST-CON-001 真实：final=true 单段 audio→恰一次 segment_done", async () => {
  await ttsSingleFinalSegment(new TtsServiceProvider());
});

test("TEST-CON-007 真实：final=false 从不发 segment_done", async () => {
  await ttsFinalFalseNeverDone(new TtsServiceProvider());
});

test("TEST-CON-007 真实：cancel 幂等且零后续事件", async () => {
  await ttsCancellation(new TtsServiceProvider());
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
  await session.speak({ segment_id: "pcm", revision: 1, text: DEMO_TEXT, final: true });
  await waitUntil(() => events.some((event) => event.type === "segment_done"), 10_000, "segment_done");
  await session.close();
  await consumed;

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
  await session.speak({ segment_id: "r1", revision: 1, text: DEMO_TEXT, final: true });
  await waitUntil(() => events.some((event) => event.type === "segment_done"), 10_000, "segment_done");
  assert.ok(session.servicePid !== undefined, "session owns a spawned pid");
  const socketDir = dirname(session.service.socketPath);
  assert.equal(statSync(socketDir).mode & 0o077, 0, "spawned socket dir is 0700");
  await session.close();
  await consumed;
  assertReclaimed(session);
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
      await assert.rejects(connection.request("tts.cancel", {}), /later P5 slice/);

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
        capacity: 4,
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
      // The snapshot accepted before end() still streams and finalizes.
      await waitUntil(() => events.some((event) => event.type === "tts.segment_done"), 10_000, "before done");
      let bytes = 0;
      for (const event of events) {
        if (event.type === "tts.audio_ready") bytes += consumer!.readNext()?.payloadBytes ?? 0;
      }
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
