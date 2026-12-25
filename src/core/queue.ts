/**
 * 有界事件队列（不变量 8：所有队列有界；progress 可合并、approval_required 与 terminal 不可丢）。
 * cancel 语义：丢弃未消费事件（docs/03 生命周期规则 3）。
 */
export class BoundedQueue<T> {
  #items: T[] = [];
  #wake: (() => void) | null = null;
  #closed = false;
  #dropped = 0;
  readonly capacity: number;

  constructor(capacity = 64) {
    if (!Number.isInteger(capacity) || capacity <= 0) throw new RangeError("capacity must be a positive integer");
    this.capacity = capacity;
  }

  get depth(): number { return this.#items.length; }
  get dropped_count(): number { return this.#dropped; }
  get closed(): boolean { return this.#closed; }

  /** 满或已关闭时返回 false 并计入 dropped，由调用方处理背压，绝不无界缓存。 */
  push(v: T): boolean {
    if (this.#closed || this.#items.length >= this.capacity) { this.#dropped++; return false; }
    this.#items.push(v);
    this.#wake?.();
    return true;
  }

  /** cancel 语义：丢弃未消费事件并关闭。 */
  abort(): void { this.#dropped += this.#items.length; this.#items = []; this.close(); }
  /** 丢弃未消费事件但不关闭；ASR reset 用它清除旧 utterance 的残留事件。 */
  clear(): void { this.#dropped += this.#items.length; this.#items = []; }
  close(): void { this.#closed = true; this.#wake?.(); }

  async *[Symbol.asyncIterator](): AsyncGenerator<T> {
    for (;;) {
      const v = this.#items.shift();
      if (v !== undefined) { yield v; continue; }
      if (this.#closed) return;
      await new Promise<void>((r) => { this.#wake = r; });
      this.#wake = null;
    }
  }
}
