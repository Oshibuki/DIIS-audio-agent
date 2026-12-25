# P0 环境调查报告

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[操作系统与内核](#操作系统与内核) · [音频栈与音频设备](#音频栈与音频设备) · [CPU、内存与 GPU 摘要](#cpu内存与-gpu-摘要) · [网络、代理与隐私测试相关环境](#网络代理与隐私测试相关环境) · [本地服务与密钥存在性](#本地服务与密钥存在性) · [工具链与开发环境](#工具链与开发环境) · [Agent CLI 存量（只读核查）](#agent-cli-存量只读核查) · [结论](#结论)


本报告记录 DIIS 0.3 目标机（与开发审计本机同一台）的操作系统、音频栈、硬件设备、网络与本地服务只读调查结论。调查时间：2026-12-25 10:24–10:45（UTC+8）。全程只读：未录音、未播放测试音、未使用 sudo、未安装软件包、未修改系统配置、未改动外部仓库文件。

证据等级说明：E4（目标机只读采集）表示命令直接在本机执行得到的实时快照；E2 表示源码静态阅读；E1 表示官方文档声明。原始命令输出均保存在 `raw/` 目录，并由 [SHA-256 清单](raw/collection-manifest.json) 逐文件登记。硬件能力对 OQ-01 的正式裁决见 [04-硬件能力报告](04-HARDWARE-CAPABILITY-REPORT.md)。

## 操作系统与内核


| 项目 | 实测值 | 证据（等级 / 原始文件） |
|---|---|---|
| 发行版 | Deepin 25（代号 crimson），ID=deepin | E4：[raw/os-release.txt](raw/os-release.txt) |
| 内核 | Linux 6.18.63-amd64-desktop-rolling（#25.01.01.42 SMP PREEMPT_DYNAMIC，x86_64） | E4：[raw/uname.txt](raw/uname.txt) |
| 主机名 | chjlxxc-PC | E4：[raw/uname.txt](raw/uname.txt) |
| 采集时运行时长 | 2 小时 30 分（说明 `/tmp` 为 tmpfs 易失目录，开机后不会保留上次会话构建产物） | E4：[raw/uptime.txt](raw/uptime.txt)、[raw/df-h.txt](raw/df-h.txt) |
| 文件系统可用空间 | `/` 可用 80 GB；`/persistent` 可用 258 GB（`/usr`、`/opt` 为其 overlay）；`/tmp` 为 3.0 GB tmpfs（当前仅用 78 MB）；`/dev/shm` 6.3 GB tmpfs | E4：[raw/df-h.txt](raw/df-h.txt) |

结论（E4）：目标 OS 为带实时抢占选项（PREEMPT_DYNAMIC）的 Deepin 25 桌面内核。`/tmp` 是容量 3 GB 的 tmpfs，**不能**用于存放 DIIS 模型权重、ORT/sherpa 依赖缓存或持久构建产物（Chotu 既有构建脚本把依赖放在 `/tmp/g2` 导致重启后失效即为实证，详见 [02-源码调查报告](02-SOURCE-AUDIT-REPORT.md)）。

## 音频栈与音频设备


### 服务与协议版本


| 组件 | 实测版本 / 状态 | 证据（等级 / 原始文件） |
|---|---|---|
| PipeWire | 编译与链接均为 1.6.4（dpkg 包 `pipewire`、`libpipewire-0.3-0` 版本 1.6.4-1deepin38） | E4：[raw/pipewire-version.txt](raw/pipewire-version.txt)、[raw/dpkg-audio-pkgs.txt](raw/dpkg-audio-pkgs.txt) |
| WirePlumber | 编译与链接均为 0.5.14（dpkg `wireplumber` 0.5.14-1deepin6） | E4：[raw/wireplumber-version.txt](raw/wireplumber-version.txt)、[raw/dpkg-audio-pkgs.txt](raw/dpkg-audio-pkgs.txt) |
| PulseAudio 兼容层 | `pipewire-pulse` 1.6.4-1deepin38；`pactl info` 服务器名 `PulseAudio (on PipeWire 1.6.4)`，服务器版本 15.0.0，协议 35，本地服务器 | E4：[raw/pactl-info.txt](raw/pactl-info.txt)、[raw/dpkg-audio-pkgs.txt](raw/dpkg-audio-pkgs.txt) |
| 默认采样规格 | float32le、2 声道、48000 Hz；声道映射 front-left,front-right | E4：[raw/pactl-info.txt](raw/pactl-info.txt) |

### ALSA 物理声卡与 PCM


| 声卡 | PCI / 编解码器与驱动 | 能力 | 证据 |
|---|---|---|---|
| card 0 `Generic` | AMD Radeon High Definition Audio Controller（PCI `03:00.1`，ID 1002:1640），驱动 `snd_hda_intel` | 仅 HDMI 0/1/2 播放（device 3/7/8），无录音设备 | E4：[raw/asound-cards.txt](raw/asound-cards.txt)、[raw/aplay-l.txt](raw/aplay-l.txt)、[raw/lspci-k-media.txt](raw/lspci-k-media.txt) |
| card 1 `Generic_1` | Ryzen HD Audio Controller（PCI `03:00.6`，ID 1022:15e3），子系统 Conexant `14f1:036f`，PCM 名 **SN6140 Analog**，驱动 `snd_hda_intel` | device 0：playback 1 + capture 1，Subdevices 1/1，物理立体声模拟输入输出 | E4：[raw/asound-pcm.txt](raw/asound-pcm.txt)、[raw/arecord-l.txt](raw/arecord-l.txt)、[raw/lspci-k-media.txt](raw/lspci-k-media.txt) |

### PipeWire 节点与默认路由


| 对象 | ID / 名称 | 关键属性 | 证据 |
|---|---|---|---|
| 默认输出 Sink（默认标记 `*`） | 60 `alsa_output.pci-0000_03_00.6.analog-stereo` | 描述 `Family 17h/19h HD Audio Controller 模拟立体声`，`media.class=Audio/Sink`，`alsa.card=1`，2 声道，音量 0.21 | E4：[raw/wpctl-status.txt](raw/wpctl-status.txt)、[raw/audio-nodes-summary.json](raw/audio-nodes-summary.json)、[raw/pactl-sinks.txt](raw/pactl-sinks.txt) |
| 默认输入 Source（默认标记 `*`） | 61 `alsa_input.pci-0000_03_00.6.analog-stereo` | `media.class=Audio/Source`，`alsa.card=1`，2 声道，音量 0.50 | E4：[raw/wpctl-status.txt](raw/wpctl-status.txt)、[raw/audio-nodes-summary.json](raw/audio-nodes-summary.json)、[raw/pactl-sources.txt](raw/pactl-sources.txt) |
| 空输出与监控源 | `null-sink`（Sink id 73）及其 Monitor | 虚拟 Sink，非物理扬声器，不能作为外放 AEC 测试默认出口 | E4：[raw/wpctl-status.txt](raw/wpctl-status.txt)、[raw/pactl-sinks.txt](raw/pactl-sinks.txt) |
| 降噪 filter-chain | 39 `effect_input.rnnoise`（`Stream/Input/Audio`，48 kHz）与 40 `effect_output.rnnoise`（`Audio/Source`，48 kHz，描述 `Noise Canceling source`） | 系统中已挂载 RNNoise 虚拟源；若 DIIS 误连该虚拟源会把第三方降噪混入采集链路并改变延迟/音色 | E4：[raw/audio-nodes-summary.json](raw/audio-nodes-summary.json) |
| 其他节点 | Dummy-Driver(30)、Freewheel-Driver(31)、Midi-Bridge(54)、bluez_midi.server(57) | 驱动/桥接节点，非音频输入输出设备 | E4：[raw/audio-nodes-summary.json](raw/audio-nodes-summary.json) |

USB 音频设备核查：`lsusb` 中仅有 Microdia Webcam（`0c45:6366`，摄像头自带麦克风但未在 PipeWire/ALSA 形成当前默认声卡 profile）、Intel AX200 蓝牙、FT9201 指纹与 USB Hub，**未插入任何 USB 声卡/耳麦接收器**（E4：[raw/lsusb.txt](raw/lsusb.txt)）。P0 未做任何录音或播放，故物理麦克风灵敏度、扬声器外放回声强度与 AEC 收敛能力**尚未实测**，按 RK-01 保留至 P3/P6 验证。

## CPU、内存与 GPU 摘要


详细硬件裁决见 [04-硬件能力报告](04-HARDWARE-CAPABILITY-REPORT.md)，此处仅列环境要点：

- CPU：AMD Ryzen 7 7840HS（8 核 16 线程，1 插槽，L3 16 MiB，最高 5137.9 MHz），E4：[raw/lscpu.txt](raw/lscpu.txt)。
- 内存：Linux 可见 `MemTotal` 13,054,092 kB（约 12.45 GiB，`free -h` 显示 12 GiB）；采集快照 `MemAvailable` 5,900,136 kB（约 5.63 GiB），Swap 分区 `/dev/nvme0n1p3` 16 GiB 已用 2.1 GiB。E4：[raw/meminfo-head.txt](raw/meminfo-head.txt)、[raw/free-h.txt](raw/free-h.txt)、[raw/swapon.txt](raw/swapon.txt)。
- GPU：AMD Radeon 780M（Phoenix1，`1002:15bf`），内核驱动 `amdgpu`，OpenGL 渲染器 radeonsi（Mesa 24.3.0）；sysfs 报告专用显存 `mem_info_vram_total` 3,221,225,472 字节（约 3 GiB 统一内存预分配）。E4：[raw/lspci-k-media.txt](raw/lspci-k-media.txt)、[raw/glxinfo-B.txt](raw/glxinfo-B.txt)、[raw/gpu-sysfs.txt](raw/gpu-sysfs.txt)。

## 网络、代理与隐私测试相关环境


| 接口 / 路由 | 实测状态 | 对 DIIS 的影响 | 证据 |
|---|---|---|---|
| `lo` | UP，127.0.0.1 | 本地回环控制入口（ADR-013）与本地模型服务通信使用 | E4：[raw/ip-link.txt](raw/ip-link.txt) |
| `wlp1s0`（WiFi） | UP，192.168.31.105/24，默认网关 192.168.31.1，metric 600 | 访问云端 Magpie 上游与 Gemini API 的出口；无线链路时延抖动需在 P9/P12 记录 | E4：[raw/ip-link.txt](raw/ip-link.txt)、[raw/ip-route.txt](raw/ip-route.txt) |
| `FlClash` TUN | UP，点对点，地址段 28.0.0.0/30，本端 28.0.0.1 | 系统存在代理 TUN 与本地代理监听（`127.0.0.1:7897`）。`TEST-SEC-002`（双 profile，ADR-015）抓包/进程归因若只看 `wlp1s0` 会漏掉 TUN 转发流量，或把本地回环转发误判为直连公网；P11 隐私验收须同时观测 TUN/物理网卡与目标地址归属 | E4：[raw/ip-link.txt](raw/ip-link.txt)、[raw/ip-route.txt](raw/ip-route.txt)、[raw/ss-ltnp.txt](raw/ss-ltnp.txt)、[raw/dpkg-audio-pkgs.txt](raw/dpkg-audio-pkgs.txt) 无 FlClash 包但接口在内核中存在 |
| Docker / libvirt 网桥 | `docker0`（172.17.0.0/16，UP）、`br-1ea6568a0398`（172.18.0.0/16，DOWN）、`virbr0`（192.168.122.1，DOWN） | 存在虚拟网桥流量，隐私验收应按「非回环外部目的 IP」口径过滤本机虚拟网段并单列说明 | E4：[raw/ip-link.txt](raw/ip-link.txt)、[raw/ip-route.txt](raw/ip-route.txt) |

## 本地服务与密钥存在性


- **Magpie 网关当前未运行**：`ss -ltnp` 无 `127.0.0.1:3425` 监听，`ps` 未发现 magpie 进程；在 2026-12-25 10:24 执行 `curl http://127.0.0.1:3425/v1/models` 返回 `Failed to connect`（退出码 7），随后用 Python 标准库只读 GET 复测仍 `Connection refused`。证据：E4，[raw/ss-ltnp.txt](raw/ss-ltnp.txt)、[raw/magpie-models.txt](raw/magpie-models.txt)。因此 **P0 无法取得 Magpie 在线模型清单快照**（不是模型列表为空，而是网关服务未启动）；这不阻塞 P0 门禁，但 P8/P11 接入真实 LLM 前必须由用户启动 Magpie 并在配置中显式指定模型名（ADR-014：模型无默认值、缺失拒启）。已登记 RK-15。
- 本机回环监听快照中可见若干开发进程端口（如 `127.0.0.1:1235`、`8765`、`7897` 及若干 3xxxx–4xxxx 高端口），未见 DIIS 自有端口占用冲突（DIIS Web 控制台的端口将在 P6 显式配置并绑定 127.0.0.1）。证据：E4，[raw/ss-ltnp.txt](raw/ss-ltnp.txt)。
- **密钥环境变量**：仅检查环境变量**名称**中是否含 `KEY`/`TOKEN`/`SECRET`，未读取任何变量值。结果仅 4 个非模型供应商密钥变量，**未发现 Gemini / Google / OpenAI API Key 环境变量**。证据：E4，[raw/env-key-names-only.txt](raw/env-key-names-only.txt)。P9 Gemini Live 真实 API 实测按既定决策（Q5、ADR-012 并行与偏差规则）预计为 `BLOCKED`，除非用户在 P9 入口提供 Key 并授权。

## 工具链与开发环境


| 工具 | 路径 | 版本 | 证据 |
|---|---|---|---|
| Node.js | `/home/chjlxxc/.workbuddy-ai/binaries/node/versions/22.12.0/bin/node`（注意不在默认非交互系统 PATH 首位，运行时配置须走 ADR-016 的 `search_path` 解析） | v22.12.0 | E4：[raw/toolchains.txt](raw/toolchains.txt) |
| Python | `/home/chjlxxc/.workbuddy/binaries/python/envs/default/bin/python3`；系统 `/usr/bin/python3`（项目 `.venv/bin/python` 指向它） | 3.13.12（默认环境） | E4：[raw/toolchains.txt](raw/toolchains.txt) |
| GCC / G++ | `/usr/bin/gcc`、`/usr/bin/g++` | 12.3.0（Deepin 12.3.0-17deepin21） | E4：[raw/toolchains.txt](raw/toolchains.txt) |
| Clang / CMake / Ninja / pkg-config | `/usr/bin/` 下 | clang 在；cmake 3.31.4；ninja 1.12.1；pkg-config 2.5.1 | E4：[raw/toolchains.txt](raw/toolchains.txt) |
| Rust | `~/.cargo/bin/rustc`、`cargo` | 已安装（本路线未采用） | E4：[raw/toolchains.txt](raw/toolchains.txt) |

本机已安装 `libpipewire-0.3-dev`（头文件与 pkg-config 1.6.4 均可用）、`libasound2-dev`（1.2.15.3）、`libpulse`/`libpulse-simple`（pkg-config 17.0）。WebRTC APM、sherpa-onnx C 头文件、系统 ORT 头文件、libsndfile、opus 仅有运行时 `.so` 而**缺开发头文件**——逐项清单与许可证见 [03-依赖与许可证报告](03-DEPENDENCY-AND-LICENSE-REPORT.md)。

## Agent CLI 存量（只读核查）


为回应 Q19「连接本机主流 Agent」意图，只读检查可执行文件与版本（未启动推理会话）：

- `codex`（`~/.npm-global/bin/codex`）：codex-cli 0.179.0；`codex-acp`（同目录）：`@agentclientprotocol/codex-acp` 2.16.1 已安装。
- `codebuddy`（`~/.local/bin/codebuddy`）：版本 2.191.9，`--help` 明确支持 `--acp` 与 `--acp-transport stdio`（ndJsonStream）；同目录另有 `codebuddy-acp-server`。
- Claude Code：本机 `claude` 2.1.346 存在（见 agent 包目录中的二进制与 CLI 输出），但 `claude-agent-acp` 桥接器在 `~/.npm-global/bin` 下**缺失**（未安装）。
- OpenCode：`~/.opencode/bin/opencode` v2.6.4 已安装（原生支持 ACP 子命令，属 P11 预置 Profile 扩展候选）。

证据：E4，[raw/agent-execs-check.txt](raw/agent-execs-check.txt)。P11 入口若要实测 Claude Code，须按 ADR-016 单独报批安装 `claude-agent-acp`，P0 未安装任何全局包。

## 结论


1. 目标机环境完全满足 P1–P5 开展本地软件与音频图开发的基本条件（PipeWire 1.6.4 dev 齐全、物理 HDA 立体声 Source/Sink 就绪、工具链现代、磁盘充足）。
2. 与早期文档假设不同的三项环境事实已在基线记录：①物理 RAM 经 780M 核显约 3 GiB 预分配后 Linux 可见约 12.45 GiB，且采集时可用内存仅约 5.63 GiB；②Magpie 本地网关审计时未运行；③Gemini Key 未配置、USB 声卡未插入。
3. P3/P6 音频接入必须**显式按节点名绑定** `alsa_input.pci-0000_03_00.6.analog-stereo` / `alsa_output.pci-0000_03_00.6.analog-stereo`（或运行时解析的稳定 ALSA card/pcm 名），不得盲目跟随默认节点或误接 `null-sink`、`effect_output.rnnoise`。
