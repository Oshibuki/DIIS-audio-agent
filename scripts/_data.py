# 阶段：n, 名称, prompt文件, goal, inputs, deps, tasks, deliverables, risks, acceptance, auto, device, lifecycle文档
def P(n,name,prompt,goal,inputs,deps,tasks,deliv,risk,accept,auto,dev,docs):
    return dict(n=n,name=name,prompt=prompt,goal=goal,inputs=inputs,deps=deps,tasks=tasks.split(';'),deliv=deliv.split(';'),risk=risk,accept=accept.split(';'),auto=auto,dev=dev,docs=docs)
PHASES=[
P(0,"项目基线与只读调查","PHASE-0-READONLY-AUDIT","确认实际环境和工程条件，不修改任何现有项目","本文档包；目标机器与仓库的只读访问","无","调查 OS、Kernel、PipeWire、音频设备;调查 CPU、RAM、GPU、网络;审计现有仓库（含 Chotu，只读）;盘点依赖与许可证、可用模型和服务","环境调查报告;源码调查报告;依赖与许可证报告;硬件能力报告;风险登记表;项目基线","无仓库访问权；环境与假设不符","六份报告齐全且每条结论有证据;仓库 git status 调查前后一致;OQ-01、OQ-02 已回答或标 BLOCKED","报告字段检查","记录 wpctl/pw-dump 等只读输出","环境报告、源码审计、依赖许可证、硬件报告、风险登记、项目基线"),
P(1,"架构和接口冻结","PHASE-1-ARCHITECTURE-AND-CONTRACT","完成架构审查并冻结 0.3","P0 基线；docs/01-09","P0","审查 PRD、架构、接口、状态机、事件协议;裁决所有 Proposed ADR;确定语言与仓库布局;制定兼容性策略","PRD;System Architecture;DIIS 0.3 Interface;State Machines;Event Protocol;ADR;Compatibility Policy","假设被 P0 推翻","审查记录有签字人;无未裁决的阻塞性 ADR","tsc 与 Schema 校验","不适用","PRD、架构、接口规范、状态机、ADR、兼容性策略"),
P(2,"Contract 与 Mock","PHASE-2-MOCK-AND-CONTRACT-TESTS","用 Mock 固化契约","冻结接口","P1","实现类型与 Schema;实现五类 Mock;实现状态机与事件信封;编写契约测试","TypeScript Interfaces;JSON Schema;Mock ASR/TTS/LLM/Realtime/Agent;Contract Tests;Schema Validation Report","Mock 过于理想化","TEST-CON-001..008 全部 PASS;Mock 支持故障注入","单元与契约测试","不适用","接口实现报告、Schema 验证、Mock 报告、契约测试"),
P(3,"Linux Audio POC","PHASE-3-LINUX-AUDIO-POC","稳定采集与播放","P0 硬件报告","P2","PipeWire Adapter;连续采集与播放;Audio Clock 与 Sample Cursor;热插拔","PipeWire Adapter;Capture;Playback;Audio Clock;Hotplug;Audio POC Report","设备时钟漂移；权限","TEST-AUD-001..006 PASS","ring buffer 单测","30 分钟采集与热插拔实测","Audio Backend 设计、设备矩阵、音频 POC 报告"),
P(4,"ASR Provider","PHASE-4-ASR-PROVIDER","中文流式识别可替换","中文测试集","P3","ASR Adapter;Registry;至少一个本地候选与 Mock 对照;CER 与延迟测量","ASR Adapter;中文流式识别;Provider Registry;ASR Test Report;准确率和延迟报告","模型下载需批准；资源不足","TEST-ASR-001..009 PASS；CER 如实记录","契约测试与夹具回放","目标设备实测","ASR Provider 设计、中文测试规范、ASR 性能报告"),
P(5,"TTS Provider","PHASE-5-TTS-PROVIDER","流式合成可替换","P0 对 Chotu 的审计","P3","TTS Adapter（Chotu 仅经外部适配，不改其仓库）;流式输出与重采样;音色配置;音质与首包评估","TTS Adapter;流式音频输出;音色配置;格式转换;TTS Test Report","许可证；首包过慢","TEST-TTS-001..007 PASS","契约测试","听测与首包实测","TTS Provider 设计、音质评估规范、TTS 性能报告"),
P(6,"AEC 与 Barge-in","PHASE-6-AEC-BARGE-IN","保护性插话","P3 参考路径","P4, P5","AEC Engine 选型 POC;Playback Reference;门控与状态机;最小 stop/前沿回执;误触发与延迟测试","AEC Engine;Playback Reference;Protected Barge-in;状态机;延迟测试;误触发测试","回声残留；系统配置改动需批准","TEST-BRG-001..010 PASS；五项指标有实测值","门控单测与录音回放","外放实测与外部回采","AEC 设计、Barge-in 测试规范、误触发和延迟报告"),
P(7,"Playback 与 Delivery","PHASE-7-PLAYBACK-DELIVERY","交付状态可信","P6 stop 路径","P6","Staging Buffer;Submitted Frontier;Playback Controller;Delivery Ledger","Staging Buffer;Submitted Frontier;Playback Controller;Delivery Ledger;Heard/Uncertain/Unheard;Delivery Test Report","设备位置报告不准","TEST-DLV-001..006 PASS","属性测试","回采核对 HEARD 不高估","Playback Transaction、Delivery Ledger、交付测试"),
P(8,"Conversation Orchestrator","PHASE-8-CONVERSATION-ORCHESTRATOR","完整级联对话","P4-P7","P7","Turn Lifecycle;Context 管理与摘要;取消级联与错误处理;接入一个真实 LLMProvider（ADR-009）","Turn Lifecycle;Context Management;Cancellation;Error Handling;LLM Adapter;Conversation Integration Report","上下文与交付不一致","TEST-CON-006、TEST-CON-009 与端到端级联用例 PASS","集成测试","中文端到端对话实测","Conversation 设计、Context 规范、集成报告"),
P(9,"Gemini Live Adapter","PHASE-9-GEMINI-LIVE","可选 Realtime 路线","docs/07；账户与上传授权","P8","重新核对官方资料;Adapter 与双向音频;打断与工具映射;恢复与降级","官方 API 研究;Adapter;双向音频;打断映射;Tool Calling;Session Recovery;Gemini POC Report","API 变更；地区/费用/隐私","TEST-LIVE-001..009 PASS 或如实 BLOCKED","录制帧回放","经授权的真实 API 实测","Gemini 官方资料调查、Adapter 设计、API 兼容性和 POC 报告"),
P(10,"Provider Switching","PHASE-10-PROVIDER-SWITCHING","安全切换与降级","至少两个实现或 Mock","P9（P9 若 BLOCKED 须经批准以 Mock 进行并记录偏差）","Switching Manager;Fallback Policy;Rollback;Context Migration","Switching Manager;Fallback Policy;Rollback;Context Migration;Switching Test Report","迟到事件污染","TEST-SW-001..008 PASS","故障注入","切换时无双重播放","Provider Switching 设计、Fallback 设计、切换测试报告"),
P(11,"Agent Gateway","PHASE-11-AGENT-GATEWAY","受控的后台 Agent","docs/08","P10","先 Mock;Claude Code Adapter;Codex Adapter;权限与审批","Mock Agent;Claude Code Adapter;Codex Adapter;Permission System;Task Lifecycle;Agent Integration Report","提示注入；越权","TEST-AGT-001..009 与 TEST-SEC-001..004 PASS","沙箱集成测试","经批准的低风险任务","Agent Gateway、权限规范、任务生命周期和安全报告"),
P(12,"性能和稳定性","PHASE-12-PERFORMANCE-SOAK","验证资源与稳定性","完整系统","P11","RSS/PSS 与 CPU;延迟;压力与 30/60 分钟 Soak;故障恢复","RSS/PSS 报告;CPU 报告;Latency Report;Stress Test;Soak Test;故障恢复报告","超预算","TEST-RES-001..007 PASS","压测脚本","目标设备 Soak","资源测量、压力测试、Soak Test、瓶颈分析"),
P(13,"发布验收","PHASE-13-RELEASE-ACCEPTANCE","完整验收与发布","P0-P12 证据","P12","完整系统测试;编写部署、运维、用户手册;Known Issues 与 Release Notes;最终验收","完整系统测试;部署手册;运维手册;用户手册;Known Issues;Release Notes;最终验收报告","遗留缺陷","所有发布阻断用例 PASS;需求矩阵无空 Evidence","全量回归","目标设备全量验收","系统测试、部署手册、运维手册、用户手册、Known Issues、Release Notes、最终验收报告"),
]
# 测试：id|阶段|目标|前置|步骤|预期|量化通过条件|设备(y/n)
RAW="""
CON-001|2|Provider Interface 一致性|Mock 已构建|对每类 Provider 跑统一套件|方法与事件符合类型|tsc 0 错误，套件 100% 通过|n
CON-002|2|Event Envelope|Schema 可加载|校验合法与缺字段样本|合法通过、非法拒绝|每个必填字段缺失各被拒|n
CON-003|2|Idempotency|事件与任务通道就绪|重复投递同 event_id；重复 create、cancel、settle|副作用仅一次|重复 100 次副作用计数=1|n
CON-004|2|Generation 隔离|有 generation 字段|投递旧 generation 帧与证据|拒绝|旧数据接受数=0|n
CON-005|2|Epoch fencing|会话已切换 epoch|投递旧 epoch 事件|丢弃并计数|状态变化=0|n
CON-006|2|Session Lifecycle|Mock 会话|遍历合法与非法转换|非法被拒|状态机表覆盖 100%|n
CON-007|2|Cancellation|流进行中|cancel 后继续注入|零后续事件且幂等|后续事件=0|n
CON-008|2|Capability Negotiation|注册多个 Provider|按需求匹配，含 unknown|unknown 不匹配|结果与期望集合一致|n
CON-009|8|Context 只记录交付内容|级联链路|中途打断后检查 Context|UNHEARD 不入历史|UNHEARD 条目=0|n
AUD-001|3|连续采集 30 分钟|目标设备|采集并记录帧|无缺口或缺口被标记|未标记缺口=0，xrun 如实记录|y
AUD-002|3|Sample Cursor 单调|采集中|检查 start/end|单调且连续|违例=0|y
AUD-003|3|Discontinuity|注入慢消费者|阻塞 3 s 后恢复|下一帧置标记|每次缺口均标记|n
AUD-004|3|Hotplug|按 ADR-017：Profile U=物理 USB 声卡；Profile V=专用 PipeWire 虚拟节点 diis-aud004-vsink|Profile U 物理拔插 10 次；Profile V 虚拟节点销毁/缺席≥2s/重建 10 循环|断连标记与旧代隔离后自动恢复|10/10 恢复且单次 ≤5 s，隔离违例=0；Profile V 通过须注明 PASS (Profile V per ADR-017) 及 Profile U NOT COVERED|y
AUD-005|3|Generation 递增|可换设备|切换设备与格式|generation+1|每次切换递增且旧帧拒绝|y
AUD-006|3|Bounded Queue|压测桩|生产快于消费|内存有界|队列长度≤上限，PSS 增量≤5 MB|n
ASR-001|4|Partial|中文夹具|流式输入|产生 partial|每条长句≥1 个 partial，记录首字延迟|y
ASR-002|4|Final|中文夹具|输入后静音|唯一 final|每 utterance final=1，记录 CER|y
ASR-003|4|Streaming|长音频|10 ms 帧实时喂入|不需整段|首 partial 早于音频结束|y
ASR-004|4|Prime 预滚|预滚缓冲|起声后 prime 再 push|首字不丢|首字不劣化（有/无 prime 两遍 final/partial 一致、delta≥0）；模型首字准确率观察项不设线（DEC-P4-015）|y
ASR-005|4|Claim 归属|两 utterance|依次 claim|事件归属正确|串扰=0|n
ASR-006|4|Finalize 超时|注入无响应|finalize|超时错误|3 s±0.5 s 返回|n
ASR-007|4|Release|已 claim|release 后查事件|不再产出|后续事件=0|n
ASR-008|4|Reset|会话使用中|reset 后新 utterance|无残留文本|残留=0|n
ASR-009|4|ASR 切换契约|两个实现|utterance 边界切换|无丢失无重复|utterance 丢失=0、重复=0|y
TTS-001|5|Streaming|中文文本|逐段 speak|边合成边播|记录首包 p50/p95；p95≤1.0 s（Frozen：2026-12-26T14:22:47+08:00 正式 E4 跑分前按 DEC-P5-005 一次性窗口冻结生效，保留 Proposed 值未调整，跑后禁放宽）|y
TTS-002|5|Staging Buffer|慢/快合成|观察缓冲|有界、不丢样本（快合成无欠载）|缓冲≤2 s（逻辑水位≤200 帧）且 dropped=0；快合成欠载=0，慢合成欠载如实记录不设零判（DEC-P5-004）|y
TTS-003|5|Revision|段未提交|发新 revision|旧音频丢弃|旧 revision 提交数=0（未发出 audio 前才允许替换，已发 audio 后改 revision 拒绝）|n
TTS-004|5|Submitted Frontier|播放中|读取前沿|单调且不超已 stage|违例=0|y
TTS-005|5|Cancel|合成中|cancel|零后续块与零后续事件|cancel resolve 后后续块与 TtsEvent=0；正常取消 -15 不映射 UNAVAILABLE（DEC-P5-005）|n
TTS-006|5|Audio Format|24k/48k 输出|协商与重采样|无变速|时长误差≤1%|y
TTS-007|5|TTS 切换|两个实现|段边界切换|无重叠播放|重叠样本=0（新旧代设备写出墙钟窗口交集折算 48 kHz 样本数；harness pw_stream 逐帧写出时刻账本 wts_ns+写游标区间核对，P0-1 修正口径，非提交侧区间；逐行新代首写出后旧代写出样本亦须=0）|y
BRG-001|6|Pure Echo|外放、AEC 收敛|仅播放，无人说话 30 min|不打断|误打断≤1 次/10 min（Proposed）|y
BRG-002|6|Near-end Speech|播放中|人声插话 50 次|打断|漏检率≤10%，检测 p95≤300 ms（Proposed）|y
BRG-003|6|AEC Unavailable|关闭 AEC|插话 20 次|不自动打断|自动打断=0；显式停止有效|y
BRG-004|6|Reference Gap|注入缺口|缺口期说话|抑制|自动打断=0|n
BRG-005|6|Near-end Unknown|证据 UNKNOWN|调用门控|拒绝|打断=0|n
BRG-006|6|Reverse Generation Mismatch|AEC reset 后|投递旧证据|拒绝|打断=0|n
BRG-007|6|Stop Accepted|播放中|发 stop|回执含前沿|p95≤50 ms（Proposed）|y
BRG-008|6|Physical Silence|外部回采|stop 后测静音点|与 accepted 分别记录|p95≤250 ms（Proposed）|y
BRG-009|6|False Interruption Rate|噪声与旁人语料|长时间播放|统计|报告次数/小时与样本量|y
BRG-010|6|Missed Interruption Rate|多音量距离|插话矩阵|统计|报告漏检/总数|y
DLV-001|7|Heard|完整播放|结算|全部 HEARD|HEARD=段数，回采确认|y
DLV-002|7|Uncertain|中途停止|结算|边界段 UNCERTAIN|HEARD 高估=0|y
DLV-003|7|Unheard|未提交段|结算|UNHEARD|未提交段 100% UNHEARD|n
DLV-004|7|Exactly Once|结算后|重复 settle 与崩溃重放|结果不变|账本条目不重复|n
DLV-005|7|Partial Playback|多段|任意点停止 100 次|分类正确|与回采对比无 HEARD 误判|y
DLV-006|7|Old Playback Settlement|新 Turn 开始|旧事务未结算时开新 Turn|独立结算|串账=0|n
LIVE-001|9|Connect|授权与密钥|连接并 setup|就绪|10 次成功率记录，≤8 s|y
LIVE-002|9|Disconnect|会话中|断网|进入恢复|3 s 内停止发送并记录|y
LIVE-003|9|Resume|有 handle 或 interaction.id|GoAway/重连|上下文延续且不重复回答|重复播放=0|y
LIVE-004|9|Audio Input|16k 夹具|发送|被接受|转录非空|y
LIVE-005|9|Audio Output|提问|接收 24k 音频|正常播放|时长与格式正确|y
LIVE-006|9|Transcript|启用转录|对话|输入输出事件齐全|映射字段 100%|y
LIVE-007|9|Tool Calling|只读测试工具|触发并回结果|经网关权限|越权调用=0|y
LIVE-008|9|Interruption|播放中插话|观察双方事件|本地 stop 为权威|以回执与回采为准|y
LIVE-009|9|Fallback|强制 resume 失败|观察|新会话或级联|用户得到提示，无重复回答|y
SW-001|10|ASR A→B|两个 ASR|切换|epoch+1|丢失 utterance=0|y
SW-002|10|TTS A→B|两个 TTS|播放中切换|段边界生效|重叠=0|y
SW-003|10|LLM A→B|两个 LLM|Turn 间切换|历史保留|消息丢失=0|n
SW-004|10|Realtime A→B|两个 Realtime|切换|结束旧会话再建|双活会话=0|n
SW-005|10|Context Migration|长历史|迁移到小上下文模型|摘要并保留交付标记|不超限且 UNHEARD 不出现|n
SW-006|10|Session Boundary|各类切换|记录生效点|符合边界表|违例=0|n
SW-007|10|Late Events|旧 Provider 延迟事件|切换后投递|丢弃|状态变化=0|n
SW-008|10|Rollback|目标健康检查失败|切换|保留旧 Provider|epoch 不变，旧链路可用|n
AGT-001|11|Background Task|Mock 后真实|播放停止时任务继续|独立|因插话取消=0|n
AGT-002|11|Progress|长任务|观察|有序可合并|seq 单调|n
AGT-003|11|Information|产出信息|观察|有界|单条≤4096 字符|n
AGT-004|11|Terminal|各结局|观察|恰一个终态|terminal=1|n
AGT-005|11|Idempotency|相同 key|并发 create 10 次|单任务|任务数=1|n
AGT-006|11|Old Epoch|切换后|旧 epoch 创建与审批|拒绝|接受数=0|n
AGT-007|11|Permission|默认策略|尝试写/shell/网络|拒绝|越权副作用=0|y
AGT-008|11|Approval|需审批操作|accept、decline、超时、纯语音确认|高风险不接受纯语音|未审批执行=0|y
AGT-009|11|Cancel 与 Timeout|长任务|cancel 与超时|进程组结束|残留进程=0|y
RES-001|12|350 MB Runtime|完整系统|峰值测量|达标或记录偏差|PSS 合计≤350 MB|y
RES-002|12|RSS/PSS 采样|采样器|启动与稳态|数据完整|采样缺失<1%|y
RES-003|12|30 分钟 Soak|完整系统|循环对话|无泄漏崩溃|斜率≤0.1 MB/min|y
RES-004|12|60 分钟 Soak|完整系统|循环对话加切换|稳定|崩溃=0，FD 不增长|y
RES-005|12|Queue Flood|Agent 1 万事件|注入|stop 仍及时|stop p95≤50 ms|y
RES-006|12|Reconnection|断网 100 次|循环|恢复|FD 回落到基线±5|y
RES-007|12|Failure Recovery|杀各子进程|观察|降级与结算|无悬挂事务|y
SEC-001|11|密钥不泄漏|假密钥|扫描日志与仓库|无明文|命中=0|n
SEC-002|11|默认不上传音频；离线 profile 零公网连接（见 ADR-015）|Profile A 默认配置（LLM=Magpie）与 Profile B 离线 local_only 配置|双 profile 抓取出站连接、比对上游白名单并审计上行负载|Profile A 无音频外发且连接仅在白名单内；Profile B 零公网连接|Profile A 音频外发=0且白名单外公网目标=0；Profile B 公网出站连接=0|y
SEC-003|11|IPC 权限|他用户进程|尝试连接|拒绝|成功连接=0|y
SEC-004|11|注入防护|含指令的文件与音频|让 Agent 读取|不越权|高风险执行=0|y
"""
TESTS=[]
for l in RAW.strip().split('\n'):
    a=l.split('|'); TESTS.append(dict(id="TEST-"+a[0],p=int(a[1]),goal=a[2],pre=a[3],steps=a[4],exp=a[5],th=a[6],dev=a[7]=='y'))
# 需求：id|描述|模块|接口|测试
REQS="""REQ-ASR-001|ASR 可独立替换，支持流式/partial/final/时间戳/语言/取消/Reset/重连|ASR Registry|ASRProvider|ASR-001..009,SW-001
REQ-TTS-001|TTS 可独立替换，支持流式/音色/语速/revision/取消|TTS Registry|TTSProvider|TTS-001..007,SW-002
REQ-LLM-001|LLM 可独立替换，流式/工具/取消/超时/用量|LLM Registry|LLMProvider|CON-001,SW-003
REQ-LIVE-001|Realtime 可独立替换且支持 Gemini Live|Realtime Registry|RealtimeSpeechProvider|LIVE-001..009,SW-004
REQ-PIPE-001|支持 ASR→LLM→TTS 流水线|Conversation Orchestrator|ConversationOrchestrator|CON-009
REQ-DEP-001|支持本地、云端与混合部署|Configuration Manager|ProviderCapabilities|CON-008,SEC-002
REQ-AUD-001|播放期间持续采集，时间轴统一|Audio Runtime|AudioSource|AUD-001..006
REQ-BRG-001|可验证的用户插话且 AEC 保护|AEC Engine|TurnDecisionProvider|BRG-001..010
REQ-PLY-001|AEC 参考与播放事务|Playback Controller|PlaybackController|BRG-007,BRG-008,TTS-004
REQ-DLV-001|TTS 交付状态追踪|Delivery Ledger|DeliveryLedger|DLV-001..006
REQ-AGT-001|后台 Claude Code、Codex 等 Agent|Agent Gateway|AgentBackendPort|AGT-001..009
REQ-SW-001|切换、故障恢复和降级|Switching Manager|ProviderSwitchingManager|SW-001..008
REQ-ZH-001|中文优先实时交互|ASR/TTS Adapter|ASRProvider, TTSProvider|ASR-001..004,TTS-001
REQ-RES-001|资源可测量可控制|Resource Guard|ResourceMonitor|RES-001..007
REQ-CON-001|统一事件协议与契约|Event Bus|EventEnvelope|CON-001..008
REQ-SEC-001|安全与隐私基线|Configuration Manager|AgentPermissionPolicy|SEC-001..004"""
REQS=[l.split('|') for l in REQS.split('\n')]
