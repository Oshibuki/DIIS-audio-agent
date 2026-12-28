/**
 * P5-V1 demo：单段 speak → 流式 PCM 事件（E3）。
 * 拉起真实 diis-tts-ltvox-service 子进程（Fake 引擎），经 UDS 控制面 +
 * memfd ring 数据面消费 audio/segment_done 事件，并把收到的 PCM 原样落盘。
 * 不宣称任何音质/首包结论（E4 归真引擎切片）。
 */
import { writeFileSync } from "node:fs";
import process from "node:process";

import type { TtsEvent } from "../schemas/diis-v0.3.schema.ts";
import { TtsServiceProvider } from "../src/tts/provider.ts";

const provider = new TtsServiceProvider();
const health = await provider.health(new AbortController().signal);
if (!health.ok) {
  console.error(`diis-tts-ltvox-service unavailable: ${health.detail}`);
  console.error("build first: npm run test:native:model-services");
  process.exit(1);
}

const pcmPath = process.argv[2] ?? "";
const session = await provider.open({
  session_id: "demo-tts",
  epoch: 1,
  signal: new AbortController().signal,
  voice: { voice_id: "ltvox-01", language: "zh-CN", rate: 1 },
  format: { sample_rate: 16000, channels: 1, format: "s16le" },
});

const pcm: Uint8Array[] = [];
let done = false;
let failed = false;
try {
  await session.speak({
    segment_id: "seg-1",
    revision: 1,
    text: "你好，DIIS。这是一段单段流式合成演示。",
    final: true,
  });
  for await (const event of session.events() as AsyncIterable<TtsEvent>) {
    if (event.type === "audio") {
      pcm.push(event.data);
      console.log(
        `audio seg=${event.segment_id} rev=${event.revision} chunk=${event.chunk_index} ` +
          `bytes=${event.data.byteLength} (${event.format.sample_rate}Hz/${event.format.channels}ch/${event.format.format}) epoch=${event.epoch}`,
      );
    } else if (event.type === "segment_done") {
      console.log(`segment_done seg=${event.segment_id} rev=${event.revision} epoch=${event.epoch}`);
      done = true;
      break;
    } else {
      console.error(`error ${event.error.code}: ${event.error.message}`);
      failed = true;
      break;
    }
  }
} finally {
  await session.close();
}

if (done && !failed) {
  if (pcmPath) {
    const total = pcm.reduce((sum, chunk) => sum + chunk.byteLength, 0);
    const merged = new Uint8Array(total);
    let offset = 0;
    for (const chunk of pcm) {
      merged.set(chunk, offset);
      offset += chunk.byteLength;
    }
    writeFileSync(pcmPath, merged);
    console.log(`wrote ${total} PCM bytes to ${pcmPath}`);
  }
  console.log(
    `P5-V1 demo OK (E3): ${pcm.length} chunks streamed over UDS+memfd, ` +
      "service child reclaimed, temp dir removed",
  );
} else {
  console.error("demo failed: no segment_done observed");
  process.exit(1);
}
