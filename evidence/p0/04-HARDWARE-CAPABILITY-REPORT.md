# P0 硬件能力报告

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[OQ-01 正式回答总表](#oq-01-正式回答总表) · [硬件与系统资源对阶段目标的承载评估](#硬件与系统资源对阶段目标的承载评估) · [OQ-01 关闭建议](#oq-01-关闭建议)


本报告正式回答 Open Question **OQ-01**（目标设备 OS / PipeWire / 声卡 / CPU / RAM / GPU），评估其对 DIIS 0.3 各阶段（P1–P13）的承载能力，并给出硬件边界与缺口。所有测量均为 P0 只读采集快照（E4），未做压力测试、录音或播放。

## OQ-01 正式回答总表


| OQ-01 子项 | 正式结论（本机实测 E4） | 原始证据 | 对路线的意义 |
|---|---|---|---|
| OS | Deepin 25（crimson），Linux 6.18.63-amd64-desktop-rolling x86_64，PREEMPT_DYNAMIC | [raw/os-release.txt](raw/os-release.txt)、[raw/uname.txt](raw/uname.txt) | 现代 Linux 桌面内核，支持 PipeWire 原生低延迟调度与 memfd 共享内存 IPC |
| PipeWire | PipeWire 1.6.4 + WirePlumber 0.5.14 + pipewire-pulse 15.0.0 兼容层；默认 48 kHz float32 立体声 | [raw/pipewire-version.txt](raw/pipewire-version.txt)、[raw/wireplumber-version.txt](raw/wireplumber-version.txt)、[raw/pactl-info.txt](raw/pactl-info.txt) | PipeWire 原生 API 开发条件齐备（dev 1.6.4）；自带 `echo-cancel` 模块可用作 P6 对照 |
| 物理声卡 | 主声卡 card 1：Conexant SN6140 Analog（PCI `03:00.6` Ryzen HD Audio Controller `1022:15e3`），1 组立体声 playback + 1 组 capture；另有 card 0 AMD HDMI 音频（3 路纯播放，无采集） | [raw/asound-cards.txt](raw/asound-cards.txt)、[raw/asound-pcm.txt](raw/asound-pcm.txt)、[raw/arecord-l.txt](raw/arecord-l.txt) | 本机自带扬声器+麦克风阵列/模拟输入可用作 P3/P6 物理 HDA 测试路径；**未插 USB 声卡**，多设备与热插拔测试缺硬件 |
| PipeWire 主节点 | Sink id 60 `alsa_output.pci-0000_03_00.6.analog-stereo`（card 1，2ch，默认）；Source id 61 `alsa_input.pci-0000_03_00.6.analog-stereo`（card 1，2ch，默认） | [raw/wpctl-status.txt](raw/wpctl-status.txt)、[raw/audio-nodes-summary.json](raw/audio-nodes-summary.json) | 默认路由指向正确物理声卡；但需绕开 `null-sink`(73) 与 RNNoise 虚拟源(39/40)，配置中显式指定节点名 |
| CPU | AMD Ryzen 7 7840HS（Zen 4），8 物理核 / 16 线程，L3 16 MiB，基础/当前缩放 68%，最高 5.138 GHz，最低 0.419 GHz，支持 AVX2 级 x86_64 桌面指令集 | [raw/lscpu.txt](raw/lscpu.txt) | 单核睿频高，足够支撑 Node 22 编排 + C++20 音频线程 + ASR（1–2 线程）+ LtVox TTS（低 RTF）并行 |
| RAM | Linux `MemTotal` = 13,054,092 kB（约 **12.45 GiB**，`free -h` 显示 12 GiB）；快照 `MemAvailable` = 5,900,136 kB（约 **5.63 GiB**），`MemFree` = 1,195,864 kB（约 1.14 GiB），Buff/Cache 4.9 GiB | [raw/meminfo-head.txt](raw/meminfo-head.txt)、[raw/free-h.txt](raw/free-h.txt) | **标称 16 GB 物理内存中约 3.55 GiB 被核显显存与固件预留占用**；当前桌面环境常驻占用较高，剩余可用内存是首要资源约束 |
| Swap | `/dev/nvme0n1p3` 交换分区 16 GiB（`free` 显示 15 GiB），已用 **2.1 GiB** | [raw/swapon.txt](raw/swapon.txt)、[raw/free-h.txt](raw/free-h.txt) | Swap 已实际使用 2.1 GiB，说明内存压力真实存在；音频实时线程若触发换页会造成爆音/延迟尖刺（须 P12 实测 RSS/PSS 与 page fault） |
| GPU | AMD Radeon 780M（Phoenix1 `[1002:15bf]` rev c7），`amdgpu` 驱动，Mesa 24.3.0（radeonsi），OpenGL 可用；sysfs `mem_info_vram_total` = 3,221,225,472 B（约 **3.00 GiB** 预分配显存） | [raw/lspci-media.txt](raw/lspci-media.txt)、[raw/lspci-k-media.txt](raw/lspci-k-media.txt)、[raw/gpu-sysfs.txt](raw/gpu-sysfs.txt)、[raw/glxinfo-B.txt](raw/glxinfo-B.txt) | 解释了「16 GB 物理内存 vs Linux 可见 12.45 GiB」差异：3 GiB 划作专用显存，另有固件/GTT 预留。DIIS 语音链路为 CPU 推理路线（不依赖 ROCm/CUDA），GPU 显存占用不影响 ASR/TTS CPU 模型加载 |
| USB 音频 | 无 USB 声卡插入（仅摄像头、蓝牙、指纹、Hub） | [raw/lsusb.txt](raw/lsusb.txt) | 用户已于 2026-12-25 确认没有 USB 声卡并批准修订 `TEST-AUD-004` 验收口径（走 ADR-017 Profile V 替代、Profile U 延期未覆盖，RK-18 保留追踪） |

## 硬件与系统资源对阶段目标的承载评估


### 1. 音频与插话链路（P3 / P6 / P7）


- **有利条件**：物理 HDA Source 与 Sink 同时处于开启状态且为默认路由（默认音量 Source 0.50、Sink 0.21）；PipeWire 原生开发头文件已装；系统已加载 `libpipewire-module-echo-cancel.so` 与 RNNoise 节点（说明本机 WirePlumber/PipeWire 具备 filter-chain 运行环境）。8 核 Zen 4 CPU 跑 48 kHz 双声道 PCM 采集/播放与 WebRTC APM 算力绰绰有余。
- **限制条件**：
  1. **P0 未验证声学回路**：未录音、未播放，因此无法判断笔记本内置麦克风拾取扬声器外放的真实回声电平与 AEC 收敛时间。RK-01（AEC 效果不足导致插话不可用）保持 **Open**，不得因硬件账面参数充足而提前关闭。
  2. **环境节点干扰**：当前存在 `effect_input.rnnoise` / `effect_output.rnnoise`（48 kHz）和 `null-sink`。若 P3 按默认 source 名搜索或用户中途改默认设备，可能采到经 RNNoise 处理后的信号，使 AEC 参考信号与非线性降噪互相干扰。P3 必须显式绑定 `alsa_input.pci-0000_03_00.6` 物理节点并校验 node.id 与 node.name。
  3. **无 USB 声卡**：OQ-08（低回声耳机路径）与 USB 热插拔恢复测试目前只能用本机扬声器/麦克风或后续插入耳机/USB 声卡完成。

### 2. 模型并发与内存预算（P4 / P5 / P6 / P8 / P11）


DIIS 采用多进程隔离（TS `voice-runtime` + C++20 `audio-worker` + 独立 ASR/TTS 模型服务进程 + 外部 ACP Agent 子进程）。结合本机可用内存约 5.63 GiB 与 Swap 已用 2.1 GiB，估算如下（内存数值为基于模型文件大小与同类运行经验的规划估算，非 P0 实测，验收以 P12 实测为准）：

| 进程角色 | 规模估算依据 | 预期常驻 RSS / PSS 量级（估算） | 风险点 |
|---|---|---|---|
| Node 22 `voice-runtime` | 基线 TS 进程 + WebSocket/HTTP/ACP 客户端 | ~80–180 MB RSS | 较小，可控 |
| C++20 `audio-worker`（PipeWire + AEC） | 无模型权重，仅音频缓冲与 AEC 状态 | ~30–80 MB RSS | 须避免缓冲区无界增长 |
| ASR 模型服务（sherpa-onnx 流式 Zipformer int8） | `bilingual-zh-en-int8` int8 encoder 43 MB + decoder/joiner ~7 MB，运行时 ORT arena/激活图约为其数倍；kit 历史报告 Zipformer PSS ~300 MB（外部仓库 E1 参考值） | ~300–600 MB RSS | 若 ORT 内存 arena 开启且非 streaming 缓存清理，峰值更高；与 Chotu 单进程 G7 报告的「全栈峰值 328.5MB」口径不同（那是其特定精简配置） |
| TTS 模型服务（LtVox 独立进程） | 词表 1.28 MB + acoustic 0.87 MB + vocoder 0.14 MB + arena，kit G6 报告 VmHWM 约 6.4 MB（模型本体外围另加 libc/libstdc++ 等） | ~20–60 MB RSS | 内存占用很小；严禁同进程双实例 |
| 外部 ACP Agent（如 `codex-acp` / `codebuddy --acp`） | Node 运行时 + CLI 本体（不含云端模型推理，推理在云端） | ~150–450 MB RSS / 个 | 若同时挂多个真实 Agent 会话会叠加；本机桌面本身已运行多个 Electron/WorkBuddy/Opencode 进程（贡献了 6.8 GiB 已用内存） |

结论：**硬件算力（8C16T Zen 4）充足，内存容量（12.45 GiB 可见、当前可用 5.63 GiB）处于「够单链路跑通、但多真实 Agent 并行与浏览器/Electron 大内存同时开时会紧」的水平**。RK-03（350 MB 音频/运行时侧预算）与新增 RK-12（内存压力与 Swap 抖动）均需保留到 P12 用 PSS 实测裁决，P6 前不应再常驻额外本地大模型（用户 Q11 弃用 Lemonade 的决定在内存层面完全正确——省下了常驻本地 LLM 的数 GB 内存）。

### 3. 网络、云上游与隐私测试硬件/系统条件


- WiFi `wlp1s0`（192.168.31.105）可承载到 Magpie 云端上游与 Gemini API 的 HTTPS/WSS 连接；Magpie 网关在本机回环时，本地段时延 <1 ms 可忽略，主要时延来自网关到上游云端的网络往返与模型首 token 生成。
- **当前 `FlClash` TUN 接口开启**（28.0.0.0/30），且 `127.0.0.1:7897` 有本地代理监听。对 ASR/TTS 纯本地测试无影响；对 Magpie 网关和 Gemini Live 来说，网关进程自身的出站是否经代理取决于 Magpie 进程的网络环境（DIIS 只能控制与 Magpie 之间的回环连接，以及 DIIS 自身的 `allow_cloud_audio: false` 约束）。
- 对 `TEST-SEC-002`（ADR-015 双 Profile）的影响：Profile A 校验「音频样本外发=0 且公网连接仅去白名单上游」时，不能只统计 `wlp1s0` 目的 IP，还要解析 FlClash TUN 上的连接，并结合进程 PID/UID（`ss -tnp` / eBPF / conntrack）做进程级归因；Profile B（`offline_local_only`）最稳妥的物理验证方式是在受控测试窗口**临时关闭 WiFi/物理出站或断开上游网络**（该操作属测试执行动作，须到 P11 测试时经用户现场批准，P0 不做断网）。

## OQ-01 关闭建议


OQ-01 要求的 OS、PipeWire、声卡、CPU、RAM、GPU 六项均已获得本机 E4 级只读实测答案，无 BLOCKED 子项，建议在 `docs/13` 正式标记为**已关闭**。附带的两个硬件未决事项转入风险与后续阶段而非留在 OQ-01：

1. 物理麦克风/扬声器声学回声与 AEC 能力：转 RK-01，P3/P6 现场实测验证。
2. USB 声卡与耳机路径硬件缺失：转 RK-18。USB 声卡原阻塞 P3 的 `TEST-AUD-004 Hotplug`（原口径物理拔插 10 次、10/10 ≤5 s）；**后续门禁确认中用户已明确答复「没有，需修订验收口径」**，故立项 [ADR-017](../../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) 以 Profile V（专用 PipeWire 虚拟节点断连/重建替代口径，判据随 P1 门禁签字生效）承担 P3 验收，物理 USB Profile U 标记 `NOT COVERED` 并保留在 P13 Known Issues，绝不伪造 PASS；耳机低回声自动插话增量验证仍在 P6 前另行确认。
