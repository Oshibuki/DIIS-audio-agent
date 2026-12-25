/**
 * Producer view of the P3 FrameRing layout (native/common/frame_ring). The
 * service advertises every byte offset on `asr.ring_ok`, so Node never assumes a
 * compiler ABI. PCM is written into the memfd slots only.
 */
import fs from "node:fs";

import type { AudioFrame } from "../../schemas/diis-v0.3.schema.ts";
import type { RingLayoutMessage } from "./protocol.ts";

const FORMAT_S16LE = 0;

export interface FrameWriteResult {
  status: "accepted" | "backpressure";
  /** false 表示这一帧没有写入（格式/大小不合法），调用方不得发送 asr.push。 */
  written: boolean;
}

export class AttachedFrameRing {
  readonly capacity: number;
  #fd: number;
  #layout: RingLayoutMessage;
  #u64 = Buffer.alloc(8);

  constructor(fd: number, layout: RingLayoutMessage, capacity: number) {
    this.#fd = fd;
    this.#layout = layout;
    this.capacity = capacity;
  }

  static attach(
    ringPid: number,
    ringFd: number,
    layout: RingLayoutMessage,
    capacity: number,
  ): AttachedFrameRing {
    // voice-runtime owns the service child; same-uid /proc/<pid>/fd is the only
    // memfd attach path available to Node (it cannot send SCM_RIGHTS).
    try {
      const fd = fs.openSync(`/proc/${ringPid}/fd/${ringFd}`, "r+");
      return new AttachedFrameRing(fd, layout, capacity);
    } catch (error) {
      throw new Error(
        `cannot attach ASR memfd via /proc/${ringPid}/fd/${ringFd}; ` +
          "ensure the service is a child process and Yama ptrace_scope allows it: " +
          (error as Error).message,
      );
    }
  }

  get dropped(): number {
    return Number(this.#readU64(this.#layout.ctrl_dropped));
  }

  write(frame: AudioFrame): FrameWriteResult {
    if (frame.format !== "s16le") return { status: "backpressure", written: false };
    const payload = Buffer.from(frame.data.buffer, frame.data.byteOffset, frame.data.byteLength);
    const maxPayload = this.#layout.slot_bytes - this.#layout.p_payload;
    if (payload.length > maxPayload) return { status: "backpressure", written: false };

    const pos = this.#readU64(this.#layout.ctrl_write_pos);
    const read = this.#readU64(this.#layout.ctrl_read_pos);
    const capacity = BigInt(this.capacity);
    let status: "accepted" | "backpressure" = "accepted";
    if (pos - read >= capacity) {
      // Drop-oldest, matching FrameRing::push; the current frame and the gap it
      // leaves behind are both marked so the consumer sees a discontinuity.
      this.#writeU64(this.#layout.ctrl_read_pos, read + 1n);
      this.#writeU64(this.#layout.ctrl_dropped, this.#readU64(this.#layout.ctrl_dropped) + 1n);
      status = "backpressure";
    }

    const slot = this.#layout.ctrl_size + Number(pos % capacity) * this.#layout.slot_bytes;
    this.#writeU64(slot + this.#layout.seq_offset, 2n * pos + 1n);
    this.#writeU64(slot + this.#layout.h_generation, BigInt(frame.generation));
    this.#writeU64(slot + this.#layout.h_sequence, BigInt(frame.sequence));
    this.#writeU64(slot + this.#layout.h_start_sample, BigInt(frame.start_sample));
    this.#writeU64(slot + this.#layout.h_end_sample, BigInt(frame.end_sample));
    this.#writeU64(slot + this.#layout.h_monotonic_timestamp_ns, BigInt(frame.monotonic_timestamp_ns));
    this.#writeU32(slot + this.#layout.h_sample_rate, frame.sample_rate);
    this.#writeU16(slot + this.#layout.h_channels, frame.channels);
    this.#writeU16(slot + this.#layout.h_format, FORMAT_S16LE);
    this.#writeU8(slot + this.#layout.h_discontinuity, frame.discontinuity || status === "backpressure" ? 1 : 0);
    this.#writeU32(slot + this.#layout.h_payload_bytes, payload.length);
    this.#writeAt(slot + this.#layout.p_payload, payload);
    this.#writeU64(slot + this.#layout.seq_offset, 2n * pos + 2n);
    this.#writeU64(this.#layout.ctrl_write_pos, pos + 1n);
    return { status, written: true };
  }

  close(): void {
    fs.closeSync(this.#fd);
  }

  #readU64(offset: number): bigint {
    fs.readSync(this.#fd, this.#u64, 0, 8, offset);
    return this.#u64.readBigUInt64LE(0);
  }

  #writeU64(offset: number, value: bigint): void {
    this.#u64.writeBigUInt64LE(value, 0);
    this.#writeAt(offset, this.#u64);
  }

  #writeU32(offset: number, value: number): void {
    const buf = Buffer.alloc(4);
    buf.writeUInt32LE(value, 0);
    this.#writeAt(offset, buf);
  }

  #writeU16(offset: number, value: number): void {
    const buf = Buffer.alloc(2);
    buf.writeUInt16LE(value, 0);
    this.#writeAt(offset, buf);
  }

  #writeU8(offset: number, value: number): void {
    this.#writeAt(offset, Buffer.from([value]));
  }

  #writeAt(offset: number, data: Buffer): void {
    fs.writeSync(this.#fd, data, 0, data.length, offset);
  }
}
