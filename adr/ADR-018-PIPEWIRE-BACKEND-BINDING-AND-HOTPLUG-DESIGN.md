# ADR-018 P3 PipeWire 设备后端按稳定 node.name 绑定、registry 热插拔与证据 Schema 分离

> 文档版本 0.3.0 ｜ 状态：Accepted ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) · [背景](#背景) · [问题](#问题) · [决策](#决策) · [替代方案](#替代方案) · [优点](#优点) · [缺点](#缺点) · [接口影响](#接口影响) · [迁移策略](#迁移策略) · [验收要求](#验收要求)


## 状态

Accepted（P3 设计评审 Q1–Q4 确认，2026-12-25；随 T8a/T8b 实现落地）

## 背景


P3 前序 T1–T7 在 Docker/CI 完成核心内核（`IDeviceBackend` 注入接缝、`AudioSource` 代次与退避状态机、`CapturePipeline` 断连标记、`AudioClock`、`FrameRing`），但 `native/audio-worker/CMakeLists.txt` 中 `DIIS_BUILD_PIPEWIRE_BACKEND` 仅有占位提示，无真实 PipeWire 后端源码。TEST-AUD-001/002/004/005 需目标机 E4 实测，依赖真实 PipeWire 采集与设备消失/重建路径。目标机为 Deepin 25 + PipeWire 1.6.4（`libpipewire-0.3` 1.6.4 开发头齐备），无物理 USB 声卡，按 [ADR-017](ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) 走 Profile V 虚拟节点替代口径。

## 问题


1. 真实后端如何绑定目标设备，既不写死随重启变化的数字 object id（[docs/17](../docs/17-COMPATIBILITY-POLICY.md) 禁止），又能覆盖物理源与 Profile V 虚拟节点两类目标？
2. null-sink 的 `.monitor` 只是 sink Node 上的一个端口，不是独立 Node global；registry 热插拔检测如何同时正确跟踪物理源节点与虚拟 sink 节点？
3. ADR-017 要求证据携带 `hotplug_profile` 区分字段，而 `schemas/audio-frame.schema.json` 属 P1 已冻结的 5 个契约 Schema 之一，如何避免改动冻结契约？

## 决策


1. **新增 `PipeWireDeviceBackend` 实现 `IDeviceBackend`**（`native/audio-worker/core/pipewire_device_backend.{h,cpp}`）：pImpl 隐藏全部 PipeWire C 类型；`pw_thread_loop` + `pw_context` + `pw_core` + `pw_stream` 采集，格式协商为 S16LE/2ch/48 kHz（对齐 `core/constants.h` 的 10 ms 帧几何）；`FakeDeviceBackend` 保持不变供 CI 使用。CMake 在 `DIIS_BUILD_PIPEWIRE_BACKEND=ON` 时用 `PkgConfig` 查找 `libpipewire-0.3` 并构建 `diis_pipewire_backend` 与 `diis_pipewire_capture_cli`。
2. **按稳定 `node.name` 绑定**：通过 `PW_KEY_TARGET_OBJECT` 指定目标 `node.name`，不使用数字 id。对 null-sink `diis-aud004-vsink`，采集绑定其 monitor 端口 `diis-aud004-vsink.monitor`。
3. **registry 热插拔与代次隔离**：`pw_registry` 监听 `PW_TYPE_INTERFACE_Node` 的 `global`/`global_remove`。匹配规则同时接受 `target_node_name == node.name` 与 `target_node_name == node.name + ".monitor"`（因 `.monitor` 是 sink Node 的端口而非独立 Node）。节点消失时置 `Recovering`、递增 `reconnect_count`、清空待发队列并设置 `discontinuity_pending`；节点重现后由 loop 线程主动 `pw_stream_disconnect` + 带完整格式参数的 `pw_stream_connect` 重建连接（AUTOCONNECT 无法单独把端口名重解析到新建节点）。每次进入 `STREAMING` 递增 `generation`，`read_frame` 发出固定 10 ms 帧并携带单调 `start_sample/end_sample`、`monotonic_timestamp_ns` 与 `discontinuity`；旧代帧在失联时已清空、绝不外发（`old_generation_accepted=0`）。
4. **xrun 如实记录**：在 `process` 回调用 `pw_stream_get_time_n` 的单调 `ticks` 与当周期实际采样数比对，超阈值即累加 `xrun_count` 并置 `discontinuity_pending`，不美化、不吞掉。
5. **证据 Schema 分离**：新增独立 Schema `evidence/audio/hotplug-evidence.schema.json`，承载 `hotplug_profile: "V_virtual_pipewire" | "U_physical_usb"` 及 T8b 验收元数据；`schemas/*.json` 的 5 个 P1 冻结契约文件（含 `audio-frame.schema.json`）零改动，`scripts/validate.py` 的 `schema-meta-validation` 计数不变。

## 替代方案


- 写死数字 object id：重启或热插拔后 id 变化即失效，违反 docs/17，否决。
- 依赖 `PW_STREAM_FLAG_AUTOCONNECT` 单独完成重连：实测对 `*.monitor` 端口名无法重解析到重建节点（仅出现 `reconnect=1` 而无 `STREAMING`/generation 递增），否决，改为 registry 事件驱动的带参主动重连。
- 修改 `audio-frame.schema.json` 增加 `hotplug_profile`：破坏 P1 冻结契约并触发 `validate.py` 计数变更，否决。
- 把热插拔证据塞进 `schemas/` 目录：会破坏 `len(S)==5` 的冻结校验，否决；改放 `evidence/audio/`。

## 优点


- 稳定 `node.name` 绑定同时覆盖物理 HDA 源与 Profile V 虚拟节点，热插拔恢复实测 ≪5 s。
- pImpl 隔离使核心库在无 PipeWire 开发头的 CI 里仍可编译，仅目标机启用真实后端。
- 证据 Schema 与 P1 冻结契约物理分离，治理脚本零改动。

## 缺点


- 虚拟节点重建需主动重连，逻辑较纯 AUTOCONNECT 复杂；依赖 registry `global` 事件时序。
- `pw_stream_get_time_n` 的 xrun 检测为启发式（阈值 `kFrameSamples`），极端抖动下可能漏报微小 xrun；E4 证据如实记录检测值，不宣称覆盖硬件时钟层。

## 接口影响


不改变 `IDeviceBackend` 与 `AudioSource`、`CapturePipeline` 的既有签名；新增 `PipeWireBackendConfig` 与 `PipeWireDeviceBackend` 诊断方法（`generation`/`xrun_count`/`reconnect_count`/`frames_emitted`）供 E4 采集 CLI 输出。新增 `evidence/audio/hotplug-evidence.schema.json` 证据 Schema；`hotplug_profile` 取值与 [ADR-017 L66](ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) 一致。

## 迁移策略


P3 T8a/T8b 一次性落地；未来补入物理 USB 声卡时，仅需把 `--node` 指向 USB 源的稳定 `node.name` 并按 Profile U 执行 10 次物理拔插，无需改后端契约。

## 验收要求


- `cmake -S native -B build/native -G Ninja -DDIIS_BUILD_PIPEWIRE_BACKEND=ON && cmake --build build/native && ctest --test-dir build/native` 全绿。
- Profile V 10 循环销毁/重建 `diis-aud004-vsink`：10/10 恢复且单次 ≤5 s、代次/帧隔离违例=0、非预期崩溃=0、默认路由与快照一致、残留 `diis-aud004-*` 节点/模块=0。
- 结果标注 `PASS (Profile V per ADR-017)` 与 `Profile U physical USB: NOT COVERED (no hardware)`，禁止裸 PASS。
