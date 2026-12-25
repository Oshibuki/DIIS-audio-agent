# EV-ASR-006-RECOVERY 引擎崩溃重连（行为断言补充，非 TEST）

> 文档版本 0.2.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [原始结果](#原始结果) · [结论](#结论)

## 范围

P4-V3（#47）的沙箱行为断言补充，等级 **E3**：真实 `diis-asr-service` 进程在音频 accept 或 `finalize` 时 `std::abort()`（`--crash-after-accepts 3` / `--crash-on-finalize` / `--crash-on-first-accept`），验证客户端：

1. 服务进程退出后按 **100 ms 退避重连一次**（`restart` 监督钩子计数 = 1）；
2. 用客户端保留的预滚窗口重新 `prime`、重新 `claim`，并重放崩溃前该 utterance 已推送的最近帧；
3. push 中崩溃恢复后可继续 `finalize`，产出恰好一个 `final`，其 range 从预滚首帧开始并覆盖已重放的 utterance 帧；
4. `finalize` 进行中崩溃时，等待中的 `finalize` 先等待恢复完成，再在新连接上重发一次，产出恰好一个 `final`，不永久挂起；
5. 重连失败（监督钩子拒绝）时，初始崩溃 + 重连失败构成连续两次失败，进入失败态并向 `events()` 下发 `UNAVAILABLE`（`retryable=false`），后续 `push` 返回 `backpressure`，只尝试一次 restart，不无限重试。

**本证据不声明任何 `docs/11` Test ID 通过。** 引擎崩溃重连在 `docs/11` 中没有对应 Test ID；这里只记录可复现的行为断言，避免冒充 TEST-ASR-006 或其他 TEST 的通过。TEST-ASR-006 的正式证据见 [EV-ASR-006](EV-ASR-006.md)。

不包含：真实 sherpa 引擎、模型权重、CER/准确率、目标机音频设备、E4 任何结论。

## 环境

沙箱 Linux（见 [EV-ENV-001](../environment/EV-ENV-001.md)）：C++20 / CMake / Ninja / g++，Node 24，无 sherpa、无模型、无声卡。构建开关 `DIIS_BUILD_MODEL_SERVICES=ON`；`DIIS_BUILD_SHERPA_ASR` 固定 OFF。

## 原始结果

复现命令：

```bash
npm run test:native:model-services
npm run test:contract
```

契约套件中的四条行为断言：

```text
✔ 引擎崩溃：客户端退避重连一次并用预滚恢复（行为断言补充，非 TEST） (119.204009ms)
✔ 引擎崩溃：finalize 进行中崩溃后重连一次并产出 final（行为断言补充，非 TEST） (117.695198ms)
✔ 引擎崩溃：无 restart 钩子时由外部监督重启并恢复（行为断言补充，非 TEST） (115.585839ms)
✔ 引擎崩溃：连续两次失败进入失败态并如实报错（行为断言补充，非 TEST） (110.487689ms)
ℹ tests 53
ℹ pass 53
ℹ fail 0
```

断言细节：

- push 恢复路径：`restarts == 1`；恢复后 `final` 数 = 1，`utterance_id == "u"`，`range.start_sample` 等于预滚首帧 `start_sample`，`range.end_sample` 等于崩溃前已推帧的 `end_sample`（证明已推帧被重放）。
- finalize 恢复路径：`restarts == 1`；`final` 数 = 1，`utterance_id == "u"`，`range.end_sample` 等于已重放帧的 `end_sample`；`finalize` 调用正常返回，未挂起。
- 无 `restart` 钩子路径：外部监督重启同一 socket 后，客户端恢复并产出 1 个 final，`reconnect_count == 1`。
- 失败路径：`restarts == 1`（只尝试一次 restart）；`error` 数 = 1，`error.code == "UNAVAILABLE"`，`error.retryable == false`，消息包含监督钩子的拒绝原因；随后 `push` 返回 `backpressure`。
- 四条测试均在约 110–120 ms 内完成，未挂起；事件队列在失败路径上主动关闭。

## 结论

崩溃重连行为（含 `finalize` 进行中崩溃）**已验证（E3，行为断言补充）**，但 **不是** 任何 `docs/11` TEST 的通过证据。目标机真实引擎崩溃行为仍属 E4，未在本证据中声明。
