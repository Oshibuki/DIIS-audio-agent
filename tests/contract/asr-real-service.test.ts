/**
 * TEST-CON-001/004/007/008 run against the real diis-asr-service binary through
 * the UDS control plane + memfd data plane. This is the P4-V1 E3 process-boundary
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
import { registerAsrServiceProvider } from "../../src/asr/index.ts";
import { AsrControlError } from "../../src/asr/protocol.ts";
import { AsrServiceProvider } from "../../src/asr/provider.ts";
import { spawnAsrService, type AsrServiceProcess } from "../../src/asr/spawn.ts";
import { asrCancellation, asrGenerationRange, asrInterfaceContract } from "./asr-conformance.ts";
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

test("P4-V1 范围：prime/release/reset 返回 UNSUPPORTED", async () => {
  await withService(async (service) => {
    const connection = await AsrControlConnection.connect(service.socketPath);
    for (const type of ["asr.prime", "asr.release", "asr.reset"]) {
      await assert.rejects(connection.request(type), (error: unknown) => {
        assert.ok(error instanceof AsrControlError);
        assert.equal(error.code, "UNSUPPORTED");
        return true;
      });
    }
    connection.close();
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
    assert.equal(ranged.at(-1)?.type === "final" && ranged.at(-1)?.range.end_sample, 480);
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
