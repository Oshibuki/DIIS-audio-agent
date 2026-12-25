# P3 Linux Audio POC — Deviations And Decisions

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [偏差与决策](#偏差与决策)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P3 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | 未指派 |
| 关联任务 | P3.1; P3.2; P3.3; P3.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-AUD-001, TEST-AUD-002, TEST-AUD-003, TEST-AUD-004, TEST-AUD-005, TEST-AUD-006 |
| 相关 Commit | N/A |

## 偏差与决策

| ID | 偏差 | 原因 | ADR | 批准人 |
|---|---|---|---|---|
| DEC-P3-001 | 引入 `IDeviceBackend` 抽象与 `FakeDeviceBackend` 作为设备注入接缝 | 使重连与时钟逻辑可在 CI 确定性测试，PipeWire 适配层仅目标机构建 | 无（P3 决策） | 项目负责人（2026-12-25 按建议批准） |
| DEC-P3-002 | 冻结采集 5 s、播放暂存 2 s、容量取 2 的幂；溢出丢最旧，缺口由消费端按 sequence/generation 置 discontinuity | 与资源预算初值一致，并使 TEST-AUD-003/006 可断言 | 无（P3 决策） | 项目负责人（2026-12-25 按建议批准） |
| DEC-P3-003 | 沙箱内安装 cmake 构建内核；不在沙箱安装 libpipewire 头文件，PipeWire 适配层仅目标机编译 | 避免与目标机 PipeWire 1.6.4 版本不一致带来的假信心 | 无（P3 决策） | 项目负责人（2026-12-25 按建议批准） |
| DEC-P3-004 | 证据分道：沙箱只产 E3，TEST-AUD-001/002/004/005 需目标机 E4 | 遵守 Evidence 规则，杜绝 E3 冒充 E4 | 无（P3 决策） | 项目负责人（2026-12-25 按建议批准） |
| DEC-P3-005 | 数据面消费者为 C++ 进程（对齐 `docs/04` 的 `diis-asr-service`），P3 用 C++ 消费进程验证 SCM_RIGHTS + mmap；TS 只校验 AudioFrame 描述符 | Node 24 无 SCM_RIGHTS/mmap 公开 API，且 ADR-008 的数据面消费者本为 C++ ASR | 无（P3 决策，澄清 T3 口径） | 项目负责人（2026-12-25 按建议批准） |
| DEC-P3-006 | `PipeWireDeviceBackend` 按稳定 `node.name` 绑定，registry 事件驱动主动重连；热插拔证据 Schema 独立于 P1 冻结的 `audio-frame.schema.json` | 数字 id 随重启变化违 docs/17；AUTOCONNECT 无法重解析 `*.monitor` 端口名；冻结契约不可改 | [ADR-018](../../adr/ADR-018-PIPEWIRE-BACKEND-BINDING-AND-HOTPLUG-DESIGN.md) | 项目负责人（2026-12-25 Q1–Q4 确认） |
