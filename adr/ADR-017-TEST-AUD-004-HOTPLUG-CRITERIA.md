# ADR-017 修订 TEST-AUD-004 热插拔验收口径（无 USB 声卡下的 PipeWire 虚拟节点替代与物理 USB 延期分离）

> 文档版本 0.3.0 ｜ 状态：见“状态”节 ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) · [背景](#背景) · [问题](#问题) · [决策](#决策) · [替代方案](#替代方案) · [优点](#优点) · [缺点](#缺点) · [接口影响](#接口影响) · [迁移策略](#迁移策略) · [验收要求](#验收要求)


## 状态


Accepted（P1 审查裁决采纳 Profile U / Profile V 分离口径；自 P1 门禁人工签字起正式生效，签字前仍处候选冻结状态；物理 USB Profile U 未覆盖声明与 RK-18/P13 披露规则不变）（日期 2026-12-25）

## 背景


P0 只读调查（EV-P0-004，`raw/lsusb.txt`、`raw/wpctl-status.txt`）确认目标机仅有内置 Conexant SN6140 Analog 物理声卡（card 1，Sink 60 / Source 61），未插入任何 USB Audio Class 声卡。原 `docs/11` 中 `TEST-AUD-004 Hotplug`（P3 阶段）前置条件为「USB 声卡」、步骤为「拔插 10 次」、量化条件为「10/10 恢复，单次 ≤5 s」且设备测试要求 E4，导致 P3 门禁在物理硬件缺失下必然 BLOCKED（风险 RK-18）。项目负责人在 2026-12-25 门禁确认中明确答复：**没有 USB 声卡，需修订验收口径**，要求通过正式 ADR 把该测试调整为当前硬件可执行的方案或延期，绝不伪造 PASS。

## 问题


如何在用户当前无 USB 声卡的前提下，既让 P3 能真实验证并验收 `audio-worker` 的「设备消失检测 → 断流标记/代次隔离 → 自动重连恢复」逻辑而不被硬件卡死，又不把软件虚拟节点测试谎称为物理 USB 真机热插拔已达标？

## 决策


1. **`TEST-AUD-004` 保留同一 Test ID，拆分为两个互不混淆的验收 Profile**：
   - **Profile U（物理 USB 真机口径，原口径完整保留，不删除）**
     - 前置条件：物理插入 USB Audio Class 声卡并经 PipeWire/WirePlumber 枚举。
     - 操作步骤：真实物理拔插 USB 声卡 10 次。
     - 预期结果与量化通过条件：10/10 自动恢复，单次恢复时间 ≤5 s，旧连接句柄/旧代帧被清理或拒绝，进程无崩溃。
     - 设备测试要求：必须（E4 物理设备）。
     - **当前状态：本机无硬件，未执行（NOT RUN / 未覆盖）**。未来任何时间补得 USB 声卡均可补跑 Profile U，并单独登记 Evidence。
   - **Profile V（无 USB 硬件时的本机替代验收口径，当前 P3 门禁适用判据）**
     - 前置条件：PipeWire 1.6.4 运行正常；创建测试专用虚拟音频节点（显式命名 `diis-aud004-vsink` 与配套 source，或经 `pactl load-module module-null-sink sink_name=diis-aud004-vsink ...` / `pw-loopback` 等 PipeWire 原生机制建立，实施时记录确切模块名与参数）。**严禁重启或卸载系统 PipeWire/WirePlumber 服务，严禁销毁或重配默认物理声卡（Sink 60/Source 61）、RNNoise 节点及他人遗留 `null-sink`**；若 `audio-worker` 只能跟随默认路由，测试脚本须先快照默认路由并在结束时通过 `trap`/finally 恢复至测试前值，同时不触碰其他节点。
     - 操作步骤：让 `audio-worker` 绑定该专用虚拟节点后，连续执行 **10 个循环**：销毁该测试虚拟节点（模拟设备拔出）→ 保持缺席 ≥2 s（覆盖一个以上重连退避窗口）→ 按原名称/参数重建测试虚拟节点（模拟设备插回）。全程采集 `audio-worker` 日志、节点事件、Sample Cursor / Discontinuity 标记与 `generation` 计数。
     - 预期结果：每次节点消失均被检测并产生断连/不连续事件（或显式 discontinuity 标记），`generation` 单调递增，旧 generation 音频帧被拒绝或隔离；进程不崩溃、不泄漏挂死句柄；节点重现后无需人工干预自动重连并恢复帧流。
     - 量化通过条件：**10/10 循环自动恢复且单次重连恢复 ≤5 s**；代次/帧隔离违例 = 0（每次断连后旧代帧产出或被当作当前帧 = 0）；非预期进程崩溃/重启 = 0；测试结束后默认 sink/source 与测试前快照一致，残留 `diis-aud004-*` 测试模块或节点 = 0。
     - 设备测试要求与结果标注：本机 PipeWire 实测（E4 本机证据，但属于**虚拟节点级**覆盖而非物理 USB 电气拔插）。P3 实测全部达标时，`TEST-AUD-004` 结果可记为 `PASS` 但**必须在结果备注与测试报告/Evidence 中同时写明 `PASS (Profile V per ADR-017)` 与 `Profile U physical USB: NOT COVERED (no hardware)`**；禁止只写裸 `PASS` 而不注明口径。
2. **门禁与发布披露联动**：
   - P3 门禁按 Profile V 判定 `TEST-AUD-004`，因此当前无 USB 声卡不再阻塞 P3；`docs/16` P3 入口条件与验收描述同步更新。
   - 风险 `RK-18` 保持 Open（范围收敛为「Profile U 物理 USB 热插拔未实测 + P6 耳机低回声增量硬件未确认」），不因 Profile V 通过而关闭物理 USB 覆盖缺口。
   - P13 Release Notes 与 Known Issues 必须显著披露「未在物理 USB 声卡上执行热插拔实测（无硬件）」，直至未来补跑 Profile U 达标。
3. **同步修订文件**：更新 `docs/11-ACCEPTANCE-TEST-SPECIFICATION.md` 的 `TEST-AUD-004` 行（`结果状态` 保持 `PLANNED`），在 `tests/acceptance-test-matrix.md` 加注修订说明（矩阵中该行保持 `PLANNED`），同步 `scripts/_data.py` 的 `AUD-004` 数据行与 `ADR-010` 相关注记，防止后续误读旧前置条件。Test ID 与 `_data.py` 中的需求追踪关系保持不变。

## 替代方案


强制用户购买/借用 USB 声卡（用户已明确无此硬件，会无限期阻塞 P3）；直接把原 `TEST-AUD-004` 标记 PASS 或 `N/A`（伪造或消解测试覆盖，否决）；通过重启 PipeWire/WirePlumber 模拟热插拔（会冲击桌面所有音频会话及默认节点，风险过大且不等同设备断连，否决）；无限期把 `TEST-AUD-004` 标 BLOCKED 并带偏差进入 P4（弱化断线重连核心能力验收，不予采用，因 Profile V 已能对本机软件重连路径做严格断言）。

## 优点


- 本机立即可执行、可重复、可自动化断言，不依赖采购或借测硬件。
- 物理 USB 口径与软件替代口径显式分离，物理覆盖缺口全程透明可追踪，绝不误导验收结论。
- 测试只针对自建专用节点，正常路径不触碰物理默认声卡与系统服务，副作用可控。

## 缺点


- PipeWire 虚拟节点销毁/重建不等价于 USB 总线枚举失败、USB 传输层 stall 或硬件时钟源漂移，物理层兼容风险仍保留至 Profile U。
- 若 P3 实现强依赖默认 sink/source 路由，测试脚本需要更谨慎的路由快照与恢复保护逻辑。

## 接口影响


不修改 `ProviderCapabilities` 或 Provider 接口签名；`audio-worker` 音频后端需对外暴露设备断开/恢复事件与 `generation`（或 `epoch`/流代次）关联字段，并在测试报告中区分 `hotplug_profile: "V_virtual_pipewire"` 与 `"U_physical_usb"` 两个取值。P1 接口冻结审查须确认音频设备事件接口能承载该区分字段（或放入测试结果元数据而非公开 Provider 契约）。

## 迁移策略


- P0 收尾时以 `Proposed` 状态入档（路线已获用户批准），P1 审查确认替代判据与接口兼容后转为 `Accepted`（自 P1 门禁人工签字起正式生效）。
- P3 实现音频 POC 时按 Profile V 编写自动化热插拔测试脚本（脚本自带清理与默认路由恢复断言）；未来若补入 USB 声卡，无需改代码契约，仅需执行 Profile U 测试脚本并追加 Evidence。

## 验收要求


- 本机无 USB 声卡条件下，P3 以 Profile V 全项达标作为 `TEST-AUD-004` 通过依据，且 Evidence 同时显式记录 `Profile U: NOT COVERED`；测试后默认音频路由无变化、无残留测试节点。
- 后续任何 Profile U 结果必须来自真实物理拔插 10 次且 10/10 ≤5 s 的 E4 记录，方可把物理 USB 覆盖从「未覆盖」改为「已覆盖」。
