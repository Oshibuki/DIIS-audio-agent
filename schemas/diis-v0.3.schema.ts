/**
 * DIIS 0.3 接口契约（规范性）。版本 0.3.0-draft。
 * 仅类型与常量，不依赖任何厂商 SDK。语义说明见 docs/03-DIIS-0.3-INTERFACE-SPECIFICATION.md
 */
export const PROTOCOL_VERSION = "0.3" as const;

/** 单调时钟纳秒，十进制字符串（JSON number 无法无损表示 u64）。 */
export type MonotonicNs = string;
/** 音频时间轴位置：某 source+generation 内的每声道采样序号，非负安全整数。 */
export type SampleIndex = number;

export interface EventEnvelope<T extends string = string, P = unknown> {
  protocol_version: typeof PROTOCOL_VERSION;
  event_id: string;
  correlation_id: string;
  session_id: string;
  /** 会话级 fencing 计数；Provider 切换或会话重建时递增。 */
  epoch: number;
  monotonic_timestamp_ns: MonotonicNs;
  type: T;
  payload: P;
}

export type ErrorCode =
  | "CANCELLED" | "TIMEOUT" | "UNAVAILABLE" | "RATE_LIMITED" | "AUTH"
  | "INVALID_ARGUMENT" | "UNSUPPORTED" | "STALE_EPOCH" | "OVERLOADED"
  | "PERMISSION_DENIED" | "INTERNAL";
export interface DiisError { code: ErrorCode; message: string; retryable: boolean; provider_id?: string }

/* ---------- Audio ---------- */
export type SampleFormat = "s16le" | "f32le";
export interface AudioFormat { sample_rate: number; channels: number; format: SampleFormat }
/** data 仅走数据面（ring buffer / shm），禁止放进 JSON Event Bus。 */
export interface AudioFrame extends AudioFormat {
  source_id: string;
  generation: number;
  sequence: number;
  start_sample: SampleIndex;
  end_sample: SampleIndex; // 不含
  discontinuity: boolean;
  monotonic_timestamp_ns: MonotonicNs;
  data: Uint8Array;
}
export interface AudioClock {
  nowNs(): bigint;
  toNs(sourceId: string, generation: number, sample: SampleIndex): bigint | null;
}
export interface AudioSource {
  readonly id: string;
  readonly format: AudioFormat;
  open(signal: AbortSignal): Promise<void>;
  /** 消费过慢时由实现丢弃并在下一帧置 discontinuity=true，绝不无界缓存。 */
  frames(): AsyncIterable<AudioFrame>;
  close(): Promise<void>;
}

export type AecHealth = "UNAVAILABLE" | "ADAPTING" | "CONVERGED" | "DEGRADED";
export type NearEnd = "NEAR_END" | "ECHO_ONLY" | "SILENCE" | "UNKNOWN";
export interface AecObservation {
  health: AecHealth;
  near_end: NearEnd;
  reference_gap: boolean;
  /** 本次证据所依据的播放参考代次。 */
  reverse_generation: number;
  near_end_duration_ms: number;
}
export interface AECProvider {
  readonly id: string;
  pushReference(frame: AudioFrame): void;
  process(capture: AudioFrame): { cleaned: AudioFrame; observation: AecObservation };
  reset(reason: string): void;
}

/* ---------- Capabilities ---------- */
export type ProviderKind = "asr" | "tts" | "llm" | "realtime" | "agent";
export type Support = "yes" | "no" | "unknown";
export interface ProviderCapabilities {
  provider_id: string;
  kind: ProviderKind;
  protocol_version: typeof PROTOCOL_VERSION;
  location: "local" | "cloud";
  streaming: Support;
  cancellation: Support;
  session_resume: Support;
  partial_results: Support;
  revision: Support;
  tool_calling: Support;
  barge_in_signal: Support;
  timestamps: Support;
  text_audio_alignment: Support;
  languages: string[];
  input_formats: AudioFormat[];
  output_formats: AudioFormat[];
  max_session_seconds: number | null; // null = 未声明
  context_limit_tokens: number | null;
  resource_profile: { expected_rss_mb: number | null; needs_gpu: boolean; needs_network: boolean };
}

export interface ProviderSession {
  readonly session_id: string;
  readonly epoch: number;
  /** 幂等；返回后不得再产出事件。 */
  cancel(reason: string): Promise<void>;
  close(): Promise<void>;
}
export interface Provider<K extends ProviderKind> {
  readonly kind: K;
  capabilities(): ProviderCapabilities;
  health(signal: AbortSignal): Promise<{ ok: boolean; detail?: string }>;
}
export interface OpenOptions { session_id: string; epoch: number; signal: AbortSignal; language?: string }

/* ---------- ASR ---------- */
export interface SampleRange { source_id: string; generation: number; start_sample: SampleIndex; end_sample: SampleIndex }
export type AsrEvent =
  | { type: "partial" | "final"; utterance_id: string; revision: number; text: string; range: SampleRange; epoch: number }
  | { type: "error"; error: DiisError; epoch: number };
export interface ASRSession extends ProviderSession {
  /** prime: 回灌预滚音频；claim: 将其归属到一个 utterance。 */
  prime(frames: AudioFrame[]): void;
  claim(utteranceId: string): void;
  push(frame: AudioFrame): "accepted" | "backpressure";
  finalize(utteranceId: string): Promise<void>;
  release(utteranceId: string): void;
  reset(): Promise<void>;
  events(): AsyncIterable<AsrEvent>;
}
export interface ASRProvider extends Provider<"asr"> { open(o: OpenOptions): Promise<ASRSession> }

/* ---------- TTS ---------- */
export interface TtsVoice { voice_id: string; language: string; rate: number }
export interface TtsSegment { segment_id: string; revision: number; text: string; final: boolean }
export type TtsEvent =
  | { type: "audio"; segment_id: string; revision: number; chunk_index: number; format: AudioFormat; data: Uint8Array; epoch: number }
  | { type: "segment_done"; segment_id: string; revision: number; epoch: number }
  | { type: "error"; error: DiisError; epoch: number };
export interface TTSSession extends ProviderSession {
  speak(segment: TtsSegment): Promise<void>;
  end(): Promise<void>;
  events(): AsyncIterable<TtsEvent>;
}
export interface TTSProvider extends Provider<"tts"> { open(o: OpenOptions & { voice: TtsVoice; format: AudioFormat }): Promise<TTSSession> }

/* ---------- LLM ---------- */
export interface ToolSpec { name: string; description: string; parameters: object }
export interface Message { role: "system" | "user" | "assistant" | "tool"; content: string; delivery?: "heard" | "uncertain"; tool_call_id?: string }
export type LlmEvent =
  | { type: "text_delta"; text: string; epoch: number }
  | { type: "tool_call"; call_id: string; name: string; arguments: unknown; epoch: number }
  | { type: "usage"; input_tokens: number; output_tokens: number; epoch: number }
  | { type: "done"; epoch: number }
  | { type: "error"; error: DiisError; epoch: number };
export interface LLMProvider extends Provider<"llm"> {
  generate(req: { messages: Message[]; tools?: ToolSpec[]; timeout_ms: number }, o: OpenOptions): AsyncIterable<LlmEvent>;
}

/* ---------- Realtime（独立层级，不继承 ASR/TTS） ---------- */
export type RealtimeEvent =
  | { type: "input_transcript" | "output_transcript"; text: string; final: boolean; epoch: number; response_id?: string }
  | { type: "speech_started" | "speech_stopped"; epoch: number }
  | { type: "audio"; response_id: string; chunk_index: number; format: AudioFormat; data: Uint8Array; epoch: number }
  | { type: "interrupted"; response_id: string; epoch: number }
  | { type: "tool_call"; call_id: string; name: string; arguments: unknown; epoch: number }
  | { type: "tool_call_cancelled"; call_id: string; epoch: number }
  | { type: "turn_idle"; response_id: string; epoch: number }
  | { type: "going_away"; time_left_ms: number | null; epoch: number }
  | { type: "resume_handle"; handle: string; epoch: number }
  | { type: "usage"; input_tokens: number; output_tokens: number; epoch: number }
  | { type: "error"; error: DiisError; epoch: number };
export interface RealtimeSession extends ProviderSession {
  pushAudio(frame: AudioFrame): "accepted" | "backpressure";
  sendText(text: string): Promise<void>;
  sendToolResult(callId: string, result: unknown, isError: boolean): Promise<void>;
  events(): AsyncIterable<RealtimeEvent>;
}
export interface RealtimeSpeechProvider extends Provider<"realtime"> {
  connect(o: OpenOptions & { history: Message[]; tools?: ToolSpec[]; resume_handle?: string }): Promise<RealtimeSession>;
}

/* ---------- Turn / Conversation ---------- */
export type BargeInReason =
  | "OK" | "NOT_PLAYING" | "AEC_UNAVAILABLE" | "AEC_NOT_CONVERGED" | "REFERENCE_GAP"
  | "NEAR_END_UNKNOWN" | "NO_NEAR_END" | "REVERSE_GENERATION_MISMATCH" | "TOO_SHORT";
export interface TurnDecisionProvider {
  decideBargeIn(obs: AecObservation, ctx: { playing: boolean; reference_generation: number; min_duration_ms: number }):
    { interrupt: boolean; reason: BargeInReason };
}
export interface ConversationOrchestrator {
  startTurn(sessionId: string): { turn_id: string; epoch: number };
  cancelTurn(turnId: string, reason: string): Promise<void>;
  context(sessionId: string): readonly Message[];
}

/* ---------- Playback / Delivery ---------- */
export interface StopReceipt {
  playback_tx_id: string;
  accepted_ns: MonotonicNs;
  /** stop 接受时已提交设备的前沿；其后数据从未提交。 */
  submitted_frontier: SampleIndex;
}
export interface PlaybackController {
  begin(txId: string, ownerToken: string, format: AudioFormat): void;
  stage(txId: string, ownerToken: string, segmentId: string, pcm: Uint8Array): "accepted" | "backpressure";
  stop(txId: string, reason: string): Promise<StopReceipt>;
  /** 物理静音仅能由设备排空观测或外部回采确认。 */
  settled(txId: string): Promise<{ played_frontier: SampleIndex; submitted_frontier: SampleIndex; confidence: "device_reported" | "estimated" }>;
}
export type DeliveryState = "HEARD" | "UNCERTAIN" | "UNHEARD";
export interface DeliverySegment { segment_id: string; text: string; start_sample: SampleIndex; end_sample: SampleIndex }
export interface DeliveryLedger {
  record(txId: string, segment: DeliverySegment): void;
  /**
   * 幂等：同一 txId 只结算一次，重复调用返回首次结果。
   * uncertaintyMargin：仅当设备确认排空（device_reported 且 played==submitted）时传 0，否则传正的裕量。
   */
  settle(txId: string, played: SampleIndex, submitted: SampleIndex, uncertaintyMargin: number): ReadonlyArray<DeliverySegment & { state: DeliveryState }>;
}

/* ---------- Agent ---------- */
export type AgentState = "CREATED" | "AWAITING_APPROVAL" | "ACTIVE" | "CANCELLING" | "SUCCEEDED" | "FAILED" | "CANCELLED" | "TIMED_OUT";
export interface AgentPermissionPolicy {
  workspace_root: string;
  allow_shell: boolean;
  allow_network: boolean;
  allow_write: boolean;
  require_approval: ("shell" | "write" | "network" | "external_side_effect")[];
}
export interface AgentTaskSpec { idempotency_key: string; instruction: string; policy: AgentPermissionPolicy; timeout_ms: number; epoch: number }
export type AgentEvent =
  | { type: "progress" | "information"; task_id: string; seq: number; text: string }
  | { type: "approval_required"; task_id: string; seq: number; approval_id: string; action: string; detail: string }
  | { type: "terminal"; task_id: string; seq: number; state: "SUCCEEDED" | "FAILED" | "CANCELLED" | "TIMED_OUT"; summary: string };
export interface AgentBackendPort extends Provider<"agent"> {
  create(spec: AgentTaskSpec): Promise<{ task_id: string; created: boolean }>;
  activate(taskId: string): Promise<void>;
  approve(taskId: string, approvalId: string, decision: "accept" | "decline"): Promise<void>;
  cancel(taskId: string, reason: string): Promise<void>;
  events(taskId: string): AsyncIterable<AgentEvent>;
}
export interface AgentGateway {
  submit(spec: AgentTaskSpec): Promise<string>;
  state(taskId: string): AgentState | undefined;
  cancel(taskId: string, reason: string): Promise<void>;
}

/* ---------- Registry / Switching / Fallback / Resource ---------- */
export type AnyProvider = ASRProvider | TTSProvider | LLMProvider | RealtimeSpeechProvider | AgentBackendPort;
export interface CapabilityRequirement { kind: ProviderKind; language?: string; need?: (keyof ProviderCapabilities)[]; local_only?: boolean }
export interface ProviderRegistry {
  register(p: AnyProvider): void;
  get(providerId: string): AnyProvider | undefined;
  match(req: CapabilityRequirement): AnyProvider[];
}
export type SwitchBoundary = "next_segment" | "next_utterance" | "next_turn" | "new_session";
export type SwitchState = "IDLE" | "CHECKING" | "PREPARING" | "DRAINING" | "COMMITTED" | "ROLLED_BACK" | "FAILED";
export interface ProviderSwitchingManager {
  switch(kind: ProviderKind, toProviderId: string, o: { reason: string; signal: AbortSignal }):
    Promise<{ state: SwitchState; boundary: SwitchBoundary; new_epoch: number; error?: DiisError }>;
}
export interface FallbackRule {
  kind: ProviderKind;
  on: ErrorCode[];
  chain: string[];
  max_attempts: number;
  /** 本地→云端降级必须显式授权，默认 false。 */
  allow_cloud_upload: boolean;
}
export interface FallbackPolicy { next(kind: ProviderKind, failedId: string, error: DiisError, tried: string[]): string | null }
export interface ResourceMonitor {
  sample(): { rss_mb: number; pss_mb: number | null; queue_depths: Record<string, number> };
  overloaded(): boolean;
}
