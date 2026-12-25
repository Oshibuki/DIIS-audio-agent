/**
 * UDS 控制面长度前缀 JSON 帧编解码（ADR-008、docs/17）。
 * 帧格式：4 字节大端无符号长度 + UTF-8 JSON 负载；帧长上限 1 MiB，超限拒绝。
 * 数据面 PCM 走 memfd SPSC ring，绝不进入本帧格式（不变量 1）。
 */
export const MAX_FRAME_BYTES = 1_048_576;

export function encodeFrame(value: unknown): Uint8Array {
  const body = new TextEncoder().encode(JSON.stringify(value));
  if (body.byteLength === 0 || body.byteLength > MAX_FRAME_BYTES) {
    throw new RangeError(`frame body length out of range: ${body.byteLength}`);
  }
  const out = new Uint8Array(4 + body.byteLength);
  new DataView(out.buffer).setUint32(0, body.byteLength, false);
  out.set(body, 4);
  return out;
}

/** 增量解码器：处理半包、粘包与多帧；返回本次可完整解析的 JSON 对象。 */
export class FrameDecoder {
  #buffer: Uint8Array<ArrayBufferLike> = new Uint8Array(0);
  get buffered_bytes(): number { return this.#buffer.length; }

  push(chunk: Uint8Array): unknown[] {
    this.#buffer = concat(this.#buffer, chunk);
    const out: unknown[] = [];
    for (;;) {
      if (this.#buffer.length < 4) break;
      const len = new DataView(this.#buffer.buffer, this.#buffer.byteOffset, this.#buffer.byteLength).getUint32(0, false);
      if (len === 0 || len > MAX_FRAME_BYTES) throw new RangeError(`invalid frame length: ${len}`);
      if (this.#buffer.length < 4 + len) break;
      const body = this.#buffer.subarray(4, 4 + len);
      out.push(JSON.parse(new TextDecoder().decode(body)));
      this.#buffer = this.#buffer.subarray(4 + len);
    }
    return out;
  }
}

function concat(a: Uint8Array, b: Uint8Array): Uint8Array {
  const out = new Uint8Array(a.length + b.length);
  out.set(a, 0); out.set(b, a.length);
  return out;
}

/** 一次性解码单帧（用于测试与定长场景）。 */
export function decodeFrame(frame: Uint8Array): unknown {
  const dec = new FrameDecoder();
  const out = dec.push(frame);
  if (out.length !== 1 || dec.buffered_bytes !== 0) throw new Error("expected exactly one frame");
  return out[0];
}
