/**
 * Consumer view of the P3 FrameRing layout for the TTS data plane. The service
 * is the only producer and never overwrites unread slots (no-loss, docs/20
 * §数据面无丢失); this side is the only reader and the only one that advances
 * read_pos (strict SPSC). Reads follow the same seqlock protocol as
 * native/common/frame_ring/frame_ring.cpp pop.
 */
import fs from "node:fs";

import type { RingLayoutMessage } from "./protocol.ts";

export interface RingChunk {
  generation: number;
  sequence: number;
  startSample: number;
  endSample: number;
  sampleRate: number;
  channels: number;
  format: number;
  discontinuity: boolean;
  payloadBytes: number;
  data: Uint8Array;
}

export class TtsRingConsumer {
  readonly capacity: number;
  #fd: number;
  #layout: RingLayoutMessage;
  #u64 = Buffer.alloc(8);
  #scratch = Buffer.alloc(8);
  #pos = 0n;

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
  ): TtsRingConsumer {
    // voice-runtime owns the service child; same-uid /proc/<pid>/fd is the only
    // memfd attach path available to Node (it cannot send SCM_RIGHTS). "r+"
    // because only ctrl_read_pos is written back (the consumer cursor).
    try {
      const fd = fs.openSync(`/proc/${ringPid}/fd/${ringFd}`, "r+");
      return new TtsRingConsumer(fd, layout, capacity);
    } catch (error) {
      throw new Error(
        `cannot attach TTS memfd via /proc/${ringPid}/fd/${ringFd}; ` +
          "ensure the service is a child process and Yama ptrace_scope allows it: " +
          (error as Error).message,
      );
    }
  }

  get dropped(): number {
    return Number(this.#readU64(this.#layout.ctrl_dropped));
  }

  /** Local mirror of the consumer cursor; the service never moves read_pos. */
  get readPos(): number {
    return Number(this.#pos);
  }

  /**
   * Pop the next published chunk, or null when nothing is stably readable yet
   * (writer mid-flight or cursor not reached). The no-loss producer means a
   * stable slot never degrades underneath us.
   */
  readNext(): RingChunk | null {
    const writePos = this.#readU64(this.#layout.ctrl_write_pos);
    if (this.#pos >= writePos) return null;
    const pos = this.#pos;
    const capacity = BigInt(this.capacity);
    const slot =
      this.#layout.ctrl_size + Number(pos % capacity) * this.#layout.slot_bytes;
    const seq = this.#readU64(slot + this.#layout.seq_offset);
    if (seq !== 2n * pos + 2n) return null;

    const payloadBytes = this.#readU32(slot + this.#layout.h_payload_bytes);
    if (payloadBytes === 0 || payloadBytes > this.#layout.slot_bytes - this.#layout.p_payload) {
      return null;
    }
    const buf = Buffer.alloc(payloadBytes);
    fs.readSync(this.#fd, buf, 0, payloadBytes, slot + this.#layout.p_payload);
    if (this.#readU64(slot + this.#layout.seq_offset) !== seq) return null; // torn read

    const chunk: RingChunk = {
      generation: Number(this.#readU64(slot + this.#layout.h_generation)),
      sequence: Number(this.#readU64(slot + this.#layout.h_sequence)),
      startSample: Number(this.#readU64(slot + this.#layout.h_start_sample)),
      endSample: Number(this.#readU64(slot + this.#layout.h_end_sample)),
      sampleRate: this.#readU32(slot + this.#layout.h_sample_rate),
      channels: this.#readU16(slot + this.#layout.h_channels),
      format: this.#readU16(slot + this.#layout.h_format),
      discontinuity: this.#readU8(slot + this.#layout.h_discontinuity) !== 0,
      payloadBytes,
      data: new Uint8Array(buf.buffer, buf.byteOffset, buf.byteLength),
    };
    // Only this consumer advances read_pos (docs/20 §ring 附着路径).
    this.#writeU64(this.#layout.ctrl_read_pos, pos + 1n);
    this.#pos = pos + 1n;
    return chunk;
  }

  close(): void {
    fs.closeSync(this.#fd);
  }

  #readU64(offset: number): bigint {
    fs.readSync(this.#fd, this.#u64, 0, 8, offset);
    return this.#u64.readBigUInt64LE(0);
  }

  #readU32(offset: number): number {
    fs.readSync(this.#fd, this.#scratch, 0, 4, offset);
    return this.#scratch.readUInt32LE(0);
  }

  #readU16(offset: number): number {
    fs.readSync(this.#fd, this.#scratch, 0, 2, offset);
    return this.#scratch.readUInt16LE(0);
  }

  #readU8(offset: number): number {
    fs.readSync(this.#fd, this.#scratch, 0, 1, offset);
    return this.#scratch.readUInt8(0);
  }

  #writeU64(offset: number, value: bigint): void {
    this.#scratch.writeBigUInt64LE(value, 0);
    fs.writeSync(this.#fd, this.#scratch, 0, 8, offset);
  }
}
