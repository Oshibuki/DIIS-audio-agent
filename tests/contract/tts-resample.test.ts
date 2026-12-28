/**
 * P5-V6 (issue #61) contract evidence: service-exit resampling + negotiated
 * 16k/24k/48k mono s16le output over the real diis-tts-ltvox-service child
 * process with the Fake engine (E3 process-boundary only — no audio-quality,
 * latency or TEST-TTS-006 numbers are claimed here; those are E4/target-device
 * scope). Assertions are on the public TtsEvent stream, the wire-level ring
 * headers and the control plane only.
 */
import test from "node:test";
import assert from "node:assert/strict";

import type { AudioFormat, TtsEvent } from "../../schemas/diis-v0.3.schema.ts";
import { TtsControlConnection } from "../../src/tts/connection.ts";
import { TtsRingConsumer } from "../../src/tts/frame-ring.ts";
import { TtsServiceProvider } from "../../src/tts/provider.ts";
import { TtsControlError, type RingOkMessage } from "../../src/tts/protocol.ts";
import { spawnTtsService } from "../../src/tts/spawn.ts";

const mono = (sample_rate: number): AudioFormat => ({ sample_rate, channels: 1, format: "s16le" });
const TEXT16 = "你好，DIIS。"; // 16 UTF-8 bytes -> 2560 engine samples (160/byte)
const TEXT7 = "abcdefg"; // 7 bytes -> 1120 samples, callback-unaligned (5.6 x 200)
const VOICE = { voice_id: "ltvox-01", language: "zh-CN" as const, rate: 1 };

function openOptions(sessionId: string, format: AudioFormat) {
  return {
    session_id: sessionId,
    epoch: 1,
    signal: new AbortController().signal,
    voice: VOICE,
    format,
  };
}

async function waitUntil(cond: () => boolean, ms: number, label: string): Promise<void> {
  const deadline = Date.now() + ms;
  while (!cond()) {
    if (Date.now() > deadline) throw new Error(`timeout waiting for ${label}`);
    await new Promise((resolve) => setTimeout(resolve, 10));
  }
}

/** Run one final segment through the public client and collect its events. */
async function collectSegment(
  provider: TtsServiceProvider,
  format: AudioFormat,
  text: string,
  sessionId: string,
): Promise<TtsEvent[]> {
  const session = await provider.open(openOptions(sessionId, format));
  try {
    await session.speak({ segment_id: "g1", revision: 1, text, final: true });
    const events: TtsEvent[] = [];
    const consumed = (async () => {
      for await (const event of session.events()) events.push(event);
    })();
    await waitUntil(() => events.some((event) => event.type === "segment_done"), 15_000, "segment_done");
    await session.end();
    await consumed;
    return events;
  } finally {
    await session.close();
  }
}

/** ceil(inputSamples * L/M) for the reduced integer ratio rate/16000 = L/M
 * (1, 3/2, 3): the exact output length the resampler boundary strategy
 * promises (resampler.h). */
function expectedSamples(inputSamples: number, rate: number): number {
  const gcd = (a: number, b: number): number => (b === 0 ? a : gcd(b, a % b));
  const g = gcd(rate, 16000);
  const up = rate / g;
  const down = 16000 / g;
  return Math.ceil((inputSamples * up) / down);
}

function utf8Bytes(text: string): number {
  return new TextEncoder().encode(text).length;
}

/* ---------------- capabilities + negotiation rejection ---------------- */

test("capabilities: output_formats 声明 16k/24k/48k mono s16le（行为断言补充，非 TEST）", () => {
  const provider = new TtsServiceProvider();
  assert.deepEqual(provider.capabilities().output_formats, [mono(16000), mono(24000), mono(48000)]);
});

test("open 协商非集内格式 reject UNSUPPORTED 且无 post-open error（行为断言补充，非 TEST）", async () => {
  const provider = new TtsServiceProvider();
  const bad: AudioFormat[] = [
    { sample_rate: 16000, channels: 1, format: "f32le" },
    { sample_rate: 24000, channels: 2, format: "s16le" },
    { sample_rate: 32000, channels: 1, format: "s16le" },
    { sample_rate: 44100, channels: 1, format: "s16le" },
    { sample_rate: 48000, channels: 1, format: "f32le" },
    mono(8000),
  ];
  for (const format of bad) {
    await assert.rejects(
      provider.open(openOptions("bad", format)),
      (error: unknown) =>
        error instanceof TtsControlError &&
        error.code === "UNSUPPORTED" &&
        error.retryable === false,
      `${format.sample_rate}/${format.channels}/${format.format} must reject UNSUPPORTED`,
    );
    // Rejected before any transport existed: nothing can emit a post-open error.
  }
});

test("服务侧对非集内格式 tts.open 回 UNSUPPORTED、合法格式回绑协商值（行为断言补充，非 TEST）", async () => {
  const service = await spawnTtsService();
  try {
    // The service is serial per connection, so each case gets its own socket.
    const rejecting = await TtsControlConnection.connect(service.socketPath, { timeoutMs: 5000 });
    const seenEvents: unknown[] = [];
    rejecting.onEvent((message) => seenEvents.push(message));
    try {
      for (const request of [
        { session_id: "raw", epoch: 0, sample_rate: 32000 },
        { session_id: "raw", epoch: 0, sample_rate: 24001 },
        { session_id: "raw", epoch: 0, sample_rate: 44100 },
        { session_id: "raw", epoch: 0, sample_rate: 24000, channels: 2, format: "s16le" },
        { session_id: "raw", epoch: 0, sample_rate: 24000, channels: 1, format: "f32le" },
      ]) {
        await assert.rejects(
          rejecting.request("tts.open", request),
          (error: unknown) => error instanceof TtsControlError && error.code === "UNSUPPORTED",
          `service must reject ${JSON.stringify(request)}`,
        );
      }
      // A rejected negotiation never produced any event (no post-open error),
      // and the same connection still negotiates a legal format afterwards.
      const ack = await rejecting.request("tts.open", {
        session_id: "raw-ok",
        epoch: 0,
        sample_rate: 24000,
      });
      assert.equal(ack.type, "tts.opened");
      assert.equal(ack.sample_rate, 24000, "open ack echoes negotiated rate");
      assert.equal(ack.channels, 1);
      assert.equal(ack.format, "s16le");
      await rejecting.request("tts.close", {});
      assert.deepEqual(seenEvents, [], "no error event follows an open rejection");
    } finally {
      rejecting.close();
    }
    for (const rate of [16000, 48000]) {
      const connection = await TtsControlConnection.connect(service.socketPath, {
        timeoutMs: 5000,
      });
      try {
        const ack = await connection.request("tts.open", {
          session_id: `ok-${rate}`,
          epoch: 0,
          sample_rate: rate,
        });
        assert.equal(ack.type, "tts.opened");
        assert.equal(ack.sample_rate, rate);
        await connection.request("tts.close", {});
      } finally {
        connection.close();
      }
    }
  } finally {
    await service.stop();
  }
});

/* ---------------- E3 full chain: Fake engine + exit resampler ---------------- */

for (const rate of [16000, 24000, 48000]) {
  test(`E3 全链路 ${rate}Hz：AudioFormat 逐 chunk 一致 + 字节数核对（行为断言补充，非 TEST）`, async () => {
    const provider = new TtsServiceProvider();
    const format = mono(rate);
    const events = await collectSegment(provider, format, TEXT16, `fmt-${rate}`);
    const audio = events.filter((event) => event.type === "audio");
    assert.ok(audio.length >= 2, "multi-chunk stream");
    let total = 0;
    audio.forEach((event, index) => {
      if (event.type !== "audio") return;
      assert.deepEqual(event.format, format, `chunk ${index} format equals negotiated`);
      assert.equal(event.chunk_index, index, "chunk_index ascends densely");
      assert.equal(event.epoch, 1);
      assert.equal(event.data.byteLength % 2, 0, "even bytes / s16le aligned");
      assert.ok(event.data.byteLength <= 1920, "chunk <= 960 output samples");
      if (index + 1 < audio.length) {
        assert.equal(event.data.byteLength, 1920, "full chunks carry 960 output samples");
      }
      total += event.data.byteLength;
    });
    const expected = expectedSamples(utf8Bytes(TEXT16) * 160, rate);
    assert.equal(total, expected * 2, "total bytes = ceil(N*L/M) samples of s16le");
    // Terminal discipline stays intact through the resampled exit.
    assert.equal(events.filter((event) => event.type === "error").length, 0);
    assert.equal(events.filter((event) => event.type === "segment_done").length, 1);
    assert.equal(events.at(-1)?.type, "segment_done");
  });
}

test("200 样本输入粒度在非 16k 出口的字节对齐（行为断言补充，非 TEST）", async () => {
  // 1120 input samples = 5.6 x 200-sample callbacks; callback boundaries
  // cannot align with 960-sample output chunks, so alignment must be proven
  // by even bytes + exact totals at the chunk level (docs/20 §格式与重采样).
  const provider = new TtsServiceProvider();
  for (const rate of [24000, 48000]) {
    const format = mono(rate);
    const events = await collectSegment(provider, format, TEXT7, `align-${rate}`);
    const audio = events.filter((event) => event.type === "audio");
    assert.ok(audio.length >= 2);
    let total = 0;
    audio.forEach((event, index) => {
      if (event.type !== "audio") return;
      assert.equal(event.data.byteLength % 2, 0, `chunk ${index} even-byte aligned`);
      if (index + 1 < audio.length) assert.equal(event.data.byteLength, 1920);
      total += event.data.byteLength;
    });
    assert.equal(total, expectedSamples(utf8Bytes(TEXT7) * 160, rate) * 2);
  }
});

test("TS 客户端零信号处理：16k 事件字节与引擎 ramp 逐样本一致（行为断言补充，非 TEST）", async () => {
  const provider = new TtsServiceProvider();
  const events = await collectSegment(provider, mono(16000), TEXT16, "pass");
  const pcm = Buffer.concat(
    events.filter((event) => event.type === "audio").map((event) => Buffer.from(event.data)),
  );
  assert.equal(pcm.length, utf8Bytes(TEXT16) * 160 * 2);
  // FakeTtsEngine emits ((s % 4000) - 2000) per sample index; the client must
  // hand these bytes through untouched (no resample, no reslice, no remix).
  for (let s = 0; s < pcm.length / 2; ++s) {
    assert.equal(pcm.readInt16LE(s * 2), (s % 4000) - 2000, `sample ${s} verbatim`);
  }
});

test("重采样出口全链路确定性：同输入两次逐字节一致（行为断言补充，非 TEST）", async () => {
  const provider = new TtsServiceProvider();
  for (const rate of [24000, 48000]) {
    const stream = async (id: string): Promise<Buffer> => {
      const events = await collectSegment(provider, mono(rate), TEXT16, id);
      return Buffer.concat(
        events.filter((event) => event.type === "audio").map((event) => Buffer.from(event.data)),
      );
    };
    const a = await stream(`det-${rate}-a`);
    const b = await stream(`det-${rate}-b`);
    assert.ok(a.length > 0 && a.equals(b), `${rate} exit byte-identical across runs`);
  }
});

test("线级证据：ring 头 sample_rate 为协商率且与 byte_length 对账（行为断言补充，非 TEST）", async () => {
  const service = await spawnTtsService();
  const connection = await TtsControlConnection.connect(service.socketPath, { timeoutMs: 5000 });
  let consumer: TtsRingConsumer | undefined;
  try {
    await connection.request("tts.open", { session_id: "wire", epoch: 0, sample_rate: 24000 });
    const ring = await connection.request<RingOkMessage>("tts.ring", {
      has_fd: false,
      capacity: 64,
      ring_bytes: 0,
      generation: 1,
    });
    consumer = TtsRingConsumer.attach(ring.ring_pid, ring.ring_fd, ring, ring.capacity);
    const events: Record<string, unknown>[] = [];
    connection.onEvent((message) => events.push(message as Record<string, unknown>));
    await connection.request("tts.speak", {
      segment_id: "g1",
      revision: 1,
      text: TEXT7,
      final: true,
    });
    await waitUntil(
      () => events.some((event) => event.type === "tts.segment_done"),
      10_000,
      "tts.segment_done",
    );
    const ready = events.filter((event) => event.type === "tts.audio_ready");
    assert.ok(ready.length >= 2);
    let total = 0;
    for (const [index, event] of ready.entries()) {
      const chunk = consumer.readNext();
      assert.ok(chunk, "advertised chunk readable");
      assert.equal(chunk.sampleRate, 24000, "wire header carries the negotiated rate");
      assert.equal(chunk.channels, 1);
      assert.equal(chunk.format, 0, "s16le");
      assert.equal(chunk.sequence, index);
      assert.equal(chunk.startSample, total / 2, "sample cursor in output samples");
      assert.equal(chunk.endSample - chunk.startSample, chunk.payloadBytes / 2);
      assert.equal(chunk.payloadBytes, event.byte_length);
      assert.equal(chunk.payloadBytes % 2, 0);
      total += chunk.payloadBytes;
    }
    assert.equal(total, expectedSamples(utf8Bytes(TEXT7) * 160, 24000) * 2);
    assert.equal(consumer.dropped, 0, "resampled exit still never drops");
    await connection.request("tts.close", {});
  } finally {
    consumer?.close();
    connection.close();
    await service.stop();
  }
});
