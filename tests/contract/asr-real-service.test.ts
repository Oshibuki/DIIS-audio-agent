/**
 * TEST-CON-001/004/007/008, TEST-ASR-005/006/007/008 and the P4-V3 crash-recovery
 * behavior assertions run against the real diis-asr-service binary through the
 * UDS control plane + memfd data plane. This is P4-V1/V2/V3 E3 process-boundary
 * evidence; it does not claim target-device accuracy (E4).
 */
import test from "node:test";
import assert from "node:assert/strict";
import { chmodSync, mkdtempSync, rmSync, statSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

import type { AudioFrame, ProviderCapabilities } from "../../schemas/diis-v0.3.schema.ts";
import { ProviderRegistryImpl } from "../../src/core/registry.ts";
import { AsrControlConnection } from "../../src/asr/connection.ts";
import { AttachedFrameRing } from "../../src/asr/frame-ring.ts";
import { registerAsrServiceProvider } from "../../src/asr/index.ts";
import { AsrControlError, type AsrControlMessage, type RingOkMessage } from "../../src/asr/protocol.ts";
import { AsrServiceProvider } from "../../src/asr/provider.ts";
import { spawnAsrService, type AsrServiceProcess } from "../../src/asr/spawn.ts";
import {
  asrCancellation,
  asrClaimOwnership,
  asrCloseIdempotent,
  asrFinalizeTimeout,
  asrGenerationRange,
  asrInterfaceContract,
  asrPrimePreRoll,
  asrPrimeSampleCap,
  asrRelease,
  asrReset,
} from "./asr-conformance.ts";
import { O0, drain } from "./_helpers.ts";

type TraceEntry = { direction: "in" | "out"; message: unknown };

function frame48k(index: number, generation = 1, fill = 0xff): AudioFrame {
  const data = new Uint8Array(480 * 2 * 2);
  data.fill(fill);
  return {
    sample_rate: 48000,
    channels: 2,
    format: "s16le",
    source_id: "mic",
    generation,
    sequence: index,
    start_sample: index * 480,
    end_sample: (index + 1) * 480,
    discontinuity: false,
    monotonic_timestamp_ns: String(index * 10_000_000),
    data,
  };
}

function frame16k(index: number): AudioFrame {
  const data = new Uint8Array(160 * 2);
  data.fill(0xff);
  return {
    sample_rate: 16000,
    channels: 1,
    format: "s16le",
    source_id: "mic",
    generation: 1,
    sequence: index,
    start_sample: index * 160,
    end_sample: (index + 1) * 160,
    discontinuity: false,
    monotonic_timestamp_ns: "0",
    data,
  };
}

function frame16k20ms(index: number): AudioFrame {
  const data = new Uint8Array(320 * 2);
  data.fill(0xff);
  return {
    sample_rate: 16000,
    channels: 1,
    format: "s16le",
    source_id: "mic",
    generation: 1,
    sequence: index,
    start_sample: index * 320,
    end_sample: (index + 1) * 320,
    discontinuity: false,
    monotonic_timestamp_ns: "0",
    data,
  };
}

async function withService<T>(fn: (service: AsrServiceProcess) => Promise<T>): Promise<T> {
  const service = await spawnAsrService();
  try {
    return await fn(service);
  } finally {
    await service.stop();
  }
}

const EXPECTED_CAPABILITIES: ProviderCapabilities = {
  provider_id: "asr-local",
  kind: "asr",
  protocol_version: "0.3",
  location: "local",
  streaming: "yes",
  cancellation: "yes",
  session_resume: "no",
  partial_results: "yes",
  revision: "yes",
  tool_calling: "no",
  barge_in_signal: "no",
  timestamps: "yes",
  text_audio_alignment: "no",
  languages: ["zh-CN", "en"],
  input_formats: [
    { sample_rate: 16000, channels: 1, format: "s16le" },
    { sample_rate: 48000, channels: 2, format: "s16le" },
  ],
  output_formats: [],
  max_session_seconds: null,
  context_limit_tokens: null,
  resource_profile: { expected_rss_mb: null, needs_gpu: false, needs_network: false },
};

test("TEST-CON-001 真实服务：握手、能力声明与 Registry 注册", async () => {
  await withService(async (service) => {
    const registry = new ProviderRegistryImpl();
    const provider = registerAsrServiceProvider(registry, { socketPath: service.socketPath });
    assert.deepEqual(provider.capabilities(), EXPECTED_CAPABILITIES);
    assert.equal((await provider.health(new AbortController().signal)).ok, true);

    const socketMode = statSync(service.socketPath).mode & 0o777;
    assert.equal(socketMode, 0o700, "socket is owner-only 0700");
    const matched = registry.match({
      kind: "asr",
      local_only: true,
      language: "zh-CN",
      need: ["streaming", "partial_results", "revision", "timestamps", "cancellation"],
    });
    assert.deepEqual(matched.map((entry) => entry.capabilities().provider_id), ["asr-local"]);
    assert.deepEqual(registry.match({ kind: "asr", need: ["session_resume"] }), []);
  });
});

test("TEST-ASR-005 真实服务：两 utterance 依次 claim，串扰=0", async () => {
  await withService(async (service) => {
    const provider = new AsrServiceProvider({ socketPath: service.socketPath });
    await asrClaimOwnership(provider, (index) => frame48k(index));
  });
});

test("TEST-ASR-007 真实服务：release 后该 utterance 不再产出事件", async () => {
  await withService(async (service) => {
    const provider = new AsrServiceProvider({ socketPath: service.socketPath });
    await asrRelease(provider, (index) => frame48k(index));
  });
});

test("TEST-ASR-008 真实服务：reset 后新 utterance 无残留文本", async () => {
  await withService(async (service) => {
    const provider = new AsrServiceProvider({ socketPath: service.socketPath });
    await asrReset(provider, (index) => frame48k(index));
  });
});

test("TEST-ASR-006 真实服务：finalize 3 s 超时返回 TIMEOUT error 且无迟到 final", async () => {
  const service = await spawnAsrService({ args: ["--no-final"] });
  try {
    const provider = new AsrServiceProvider({
      socketPath: service.socketPath,
      input: { sample_rate: 16000, channels: 1, format: "s16le" },
    });
    await asrFinalizeTimeout(provider, (index) => frame16k(index));
  } finally {
    await service.stop();
  }
});

test("引擎崩溃：客户端退避重连一次并用预滚恢复（行为断言补充，非 TEST）", async () => {
  const directory = mkdtempSync(join(tmpdir(), "diis-asr-crash-"));
  const socketPath = join(directory, "asr.sock");
  let service = await spawnAsrService({ socketPath, args: ["--crash-after-accepts", "3"] });
  let restarts = 0;
  const provider = new AsrServiceProvider({
    socketPath,
    input: { sample_rate: 16000, channels: 1, format: "s16le" },
    restart: async () => {
      restarts++;
      await service.stop();
      service = await spawnAsrService({ socketPath });
    },
  });
  try {
    const session = await provider.open(O0);
    const pre = [frame16k(0), frame16k(1), frame16k(2)];
    session.prime(pre);
    session.claim("u");
    session.push(frame16k(3)); // FakeAsrEngine aborts the service process here.

    let finalized = false;
    for (let i = 0; i < 40 && !finalized; i++) {
      try {
        await session.finalize("u");
        finalized = true;
      } catch {
        await new Promise((resolve) => setTimeout(resolve, 50));
      }
    }
    assert.equal(finalized, true, "finalize succeeded after one reconnect");
    assert.equal((session as unknown as { reconnect_count: number }).reconnect_count, 1);
    await session.close();
    const events = await drain(session.events());
    assert.equal(restarts, 1, "exactly one reconnect attempt");
    const finals = events.filter((event) => event.type === "final");
    assert.equal(finals.length, 1, "recovered utterance produced one final");
    assert.ok(finals[0].type === "final" && finals[0].utterance_id === "u");
    assert.equal(finals[0].range.start_sample, pre[0].start_sample, "pre-roll restored the range start");
    assert.equal(finals[0].range.end_sample, frame16k(3).end_sample, "pushed frame was replayed");
  } finally {
    await service.stop();
    rmSync(directory, { recursive: true, force: true });
  }
});

test("引擎崩溃：finalize 进行中崩溃后重连一次并产出 final（行为断言补充，非 TEST）", async () => {
  const directory = mkdtempSync(join(tmpdir(), "diis-asr-finalize-crash-"));
  const socketPath = join(directory, "asr.sock");
  let service = await spawnAsrService({ socketPath, args: ["--crash-on-finalize"] });
  let restarts = 0;
  const provider = new AsrServiceProvider({
    socketPath,
    input: { sample_rate: 16000, channels: 1, format: "s16le" },
    restart: async () => {
      restarts++;
      await service.stop();
      service = await spawnAsrService({ socketPath });
    },
  });
  try {
    const session = await provider.open(O0);
    session.claim("u");
    session.push(frame16k(0));
    await session.finalize("u"); // FakeAsrEngine aborts while the finalize is pending.
    assert.equal((session as unknown as { reconnect_count: number }).reconnect_count, 1);
    await session.close();
    const events = await drain(session.events());
    assert.equal(restarts, 1, "exactly one reconnect attempt");
    const finals = events.filter((event) => event.type === "final");
    assert.equal(finals.length, 1, "recovered finalize produced one final");
    assert.ok(finals[0].type === "final" && finals[0].utterance_id === "u");
    assert.equal(finals[0].range.end_sample, frame16k(0).end_sample, "replayed utterance frame");
  } finally {
    await service.stop();
    rmSync(directory, { recursive: true, force: true });
  }
});

test("引擎崩溃：无 restart 钩子时由外部监督重启并恢复（行为断言补充，非 TEST）", async () => {
  const directory = mkdtempSync(join(tmpdir(), "diis-asr-external-"));
  const socketPath = join(directory, "asr.sock");
  let service = await spawnAsrService({ socketPath, args: ["--crash-on-first-accept"] });
  const provider = new AsrServiceProvider({
    socketPath,
    input: { sample_rate: 16000, channels: 1, format: "s16le" },
  });
  try {
    const session = await provider.open(O0);
    session.claim("u");
    session.push(frame16k(0)); // The service aborts; an external supervisor restarts it.
    await service.stop();
    service = await spawnAsrService({ socketPath });

    let finalized = false;
    for (let i = 0; i < 40 && !finalized; i++) {
      try {
        await session.finalize("u");
        finalized = true;
      } catch {
        await new Promise((resolve) => setTimeout(resolve, 50));
      }
    }
    assert.equal(finalized, true, "finalize succeeded after external restart");
    assert.equal((session as unknown as { reconnect_count: number }).reconnect_count, 1);
    await session.close();
    const events = await drain(session.events());
    assert.equal(events.filter((event) => event.type === "final").length, 1);
  } finally {
    await service.stop();
    rmSync(directory, { recursive: true, force: true });
  }
});

test("引擎崩溃：连续两次失败进入失败态并如实报错（行为断言补充，非 TEST）", async () => {
  const directory = mkdtempSync(join(tmpdir(), "diis-asr-fail-"));
  const socketPath = join(directory, "asr.sock");
  const service = await spawnAsrService({ socketPath, args: ["--crash-on-first-accept"] });
  let restarts = 0;
  const provider = new AsrServiceProvider({
    socketPath,
    input: { sample_rate: 16000, channels: 1, format: "s16le" },
    restart: async () => {
      restarts++;
      throw new Error("restart refused");
    },
  });
  try {
    const session = await provider.open(O0);
    session.claim("u");
    session.push(frame16k(0)); // The first failure: the service aborts.
    const events = await Promise.race([
      drain(session.events()),
      new Promise<never>((_, reject) => setTimeout(() => reject(new Error("events did not close")), 3000)),
    ]);
    const errors = events.filter((event) => event.type === "error");
    assert.equal(errors.length, 1, "one failure error");
    assert.ok(errors[0].type === "error");
    assert.equal(errors[0].error.code, "UNAVAILABLE");
    assert.equal(errors[0].error.retryable, false);
    assert.ok(errors[0].error.message.includes("restart refused"));
    assert.equal(restarts, 1, "one restart attempt, not an infinite retry loop");
    assert.equal(session.push(frame16k(1)), "backpressure");
  } finally {
    await service.stop();
    rmSync(directory, { recursive: true, force: true });
  }
});

test("prime 预滚：claim 后首个事件 range 从预滚首帧开始", async () => {
  await withService(async (service) => {
    const provider = new AsrServiceProvider({
      socketPath: service.socketPath,
      input: { sample_rate: 16000, channels: 1, format: "s16le" },
    });
    await asrPrimePreRoll(provider, (index) => frame16k(index));
  });
});

test("prime 预滚按 2 s 采样上限截断（20 ms 帧）", async () => {
  await withService(async (service) => {
    const provider = new AsrServiceProvider({
      socketPath: service.socketPath,
      input: { sample_rate: 16000, channels: 1, format: "s16le" },
    });
    await asrPrimeSampleCap(provider, (index) => frame16k20ms(index));
  });
});

test("close/cancel 幂等且零后续事件", async () => {
  await withService(async (service) => {
    const provider = new AsrServiceProvider({ socketPath: service.socketPath });
    await asrCloseIdempotent(provider);
  });
});

test("P4-V1 安全边界：拒绝非 0700 socket 父目录", async () => {
  const directory = mkdtempSync(join(tmpdir(), "diis-asr-public-"));
  chmodSync(directory, 0o755);
  try {
    await assert.rejects(
      spawnAsrService({ socketPath: join(directory, "asr.sock") }),
      /socket parent dir must be 0700/,
    );
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
});

test("TEST-CON-001 真实服务：claim/push/finalize 产出 partial 与唯一 final", async () => {
  await withService(async (service) => {
    const provider = new AsrServiceProvider({ socketPath: service.socketPath });
    await asrInterfaceContract(provider, (index) => frame48k(index));
  });
});

test("TEST-CON-004 真实服务：事件 sample range 使用 16 kHz 采样数并保留 generation", async () => {
  await withService(async (service) => {
    const provider = new AsrServiceProvider({ socketPath: service.socketPath });
    await asrGenerationRange(provider, (index) => frame48k(index, 5));
    // 48 kHz 输入下 3 个 10 ms 帧 = 480 个 16 kHz 采样，且不是 1440 个 48 kHz 采样。
    const session = await provider.open(O0);
    session.claim("range");
    for (let i = 0; i < 3; i++) session.push(frame48k(i, 7));
    await session.finalize("range");
    await session.close();
    const ranged = (await drain(session.events())).filter(
      (event) => event.type === "partial" || event.type === "final",
    );
    assert.ok(ranged.length > 0);
    const last = ranged.at(-1);
    assert.ok(last?.type === "final");
    assert.equal(last.range.end_sample, 480);
    assert.ok(ranged.every((event) => (event.type === "partial" || event.type === "final") && event.epoch === 0));
  });
});

test("TEST-CON-001 真实服务：PCM16K 单声道契约帧按 1:1 直通", async () => {
  await withService(async (service) => {
    const provider = new AsrServiceProvider({
      socketPath: service.socketPath,
      input: { sample_rate: 16000, channels: 1, format: "s16le" },
    });
    await asrInterfaceContract(provider, (index) => frame16k(index));
  });
});

test("TEST-CON-007 真实服务：cancel 幂等且零后续事件", async () => {
  await withService(async (service) => {
    const provider = new AsrServiceProvider({ socketPath: service.socketPath });
    await asrCancellation(provider, (index) => frame48k(index));
  });
});

test("核心不变量 1：真实链路控制面 JSON 不含 PCM", async () => {
  await withService(async (service) => {
    const trace: TraceEntry[] = [];
    const provider = new AsrServiceProvider({
      socketPath: service.socketPath,
      trace: (direction, message) => trace.push({ direction, message }),
    });
    const session = await provider.open(O0);
    session.claim("pcm");
    for (let i = 0; i < 4; i++) session.push(frame48k(i, 1, 0xff));
    await session.finalize("pcm");
    await session.close();
    await drain(session.events());

    const pushes = trace.filter(
      ({ direction, message }) => direction === "out" && (message as { type?: string }).type === "asr.push",
    );
    assert.equal(pushes.length, 4);
    for (const { message } of pushes) {
      const push = message as Record<string, unknown>;
      assert.equal(push.byte_length, 1920);
      assert.equal("data" in push, false);
      assert.equal("pcm" in push, false);
    }
    for (const { message } of trace) {
      const json = JSON.stringify(message);
      assert.equal(json.includes('"data":'), false);
      assert.equal(json.includes('"pcm":'), false);
      assert.ok(Buffer.byteLength(json) < 4096, "control frame stays small");
      assert.equal(Buffer.from(json, "utf8").includes(Buffer.from([0xff])), false, "PCM byte never enters JSON");
    }
  });
});

async function rawSession(service: AsrServiceProcess, epoch: number, capacity = 4) {
  const connection = await AsrControlConnection.connect(service.socketPath);
  await connection.request("asr.open", { session_id: "raw", epoch });
  const ring = await connection.request<RingOkMessage>("asr.ring", {
    has_fd: false,
    capacity,
    ring_bytes: 0,
    source_id: "mic",
    generation: 1,
    sample_rate: 16000,
    channels: 1,
  });
  const frames = AttachedFrameRing.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
  return { connection, frames };
}

function pushMessage(frame: AudioFrame, epoch: number, extra: Record<string, unknown> = {}) {
  return {
    sequence: frame.sequence,
    start_sample: frame.start_sample,
    end_sample: frame.end_sample,
    monotonic_timestamp_ns: frame.monotonic_timestamp_ns,
    generation: frame.generation,
    epoch,
    discontinuity: frame.discontinuity,
    backpressure: false,
    byte_length: frame.data.byteLength,
    ...extra,
  };
}

test("背压：ring 满时 write 返回 backpressure 并丢最旧", async () => {
  await withService(async (service) => {
    const { connection, frames } = await rawSession(service, 0, 2);
    try {
      assert.deepEqual(frames.write(frame16k(0)), { status: "accepted", written: true });
      assert.deepEqual(frames.write(frame16k(1)), { status: "accepted", written: true });
      const third = frames.write(frame16k(2));
      assert.equal(third.status, "backpressure");
      assert.equal(third.written, true);
      assert.equal(frames.dropped, 1);
    } finally {
      frames.close();
      connection.close();
    }
  });
});

test("旧 epoch：服务入口拒绝并计数，正确 epoch 随后接受", async () => {
  await withService(async (service) => {
    const { connection, frames } = await rawSession(service, 5, 4);
    try {
      await connection.request("asr.claim", { utterance_id: "u" });
      const f = frame16k(0);
      frames.write(f);
      await assert.rejects(connection.request("asr.push", pushMessage(f, 4)), (error: unknown) => {
        assert.ok(error instanceof AsrControlError);
        assert.equal(error.code, "STALE_EPOCH");
        return true;
      });
      const stale = await connection.request("asr.stats");
      assert.ok(Number(stale.rejected_stale_epochs) >= 1);
      // The stale request did not consume the ring frame.
      await connection.request("asr.push", pushMessage(f, 5));
    } finally {
      frames.close();
      connection.close();
    }
  });
});

test("不连续：标记传播到事件并计数", async () => {
  await withService(async (service) => {
    const incoming: AsrControlMessage[] = [];
    const provider = new AsrServiceProvider({
      socketPath: service.socketPath,
      input: { sample_rate: 16000, channels: 1, format: "s16le" },
      trace: (direction, message) => {
        if (direction === "in") incoming.push(message as AsrControlMessage);
      },
    });
    const session = await provider.open(O0);
    session.claim("u");
    session.push(frame16k(0));
    session.push({ ...frame16k(1), discontinuity: true });
    await session.finalize("u");
    await session.close();
    await drain(session.events());

    const partials = incoming.filter((message) => message.type === "asr.partial");
    assert.ok(partials.some((message) => message.discontinuity === true), "partial carries discontinuity");
    assert.ok((session as unknown as { discontinuity_count: number }).discontinuity_count >= 1);
  });
});

test("ring 溢出：服务计数并置不连续", async () => {
  await withService(async (service) => {
    const { connection, frames } = await rawSession(service, 0, 2);
    try {
      await connection.request("asr.claim", { utterance_id: "u" });
      for (let i = 0; i < 3; i++) frames.write(frame16k(i));
      const before = await connection.request("asr.stats");
      assert.equal(Number(before.ring_overflows), 0);
      await connection.request("asr.push", pushMessage(frame16k(1), 0));
      const stats = await connection.request("asr.stats");
      assert.ok(Number(stats.ring_overflows) >= 1);
      assert.ok(Number(stats.discontinuity_count) >= 1);
    } finally {
      frames.close();
      connection.close();
    }
  });
});
