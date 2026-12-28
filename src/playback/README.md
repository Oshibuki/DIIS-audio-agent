# P6 播放控制面与本地 Web 控制台（ADR-013）

> 文档版本 0.3.1 ｜ 状态：Draft ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [本地启动](#本地启动) · [页面验证](#页面验证) · [自动测试](#自动测试) · [接口与安全边界](#接口与安全边界)

## 范围


P6（工单 #75）最小 `StopReceipt{playback_tx_id, accepted_ns, submitted_frontier}` 控制面（native + TS 客户端）与 ADR-013 极简本地 Web 控制台。控制台展示 AEC 健康度、near-end 状态、门控原因、barge-in 状态机状态（`barge_in_state`）、九枚举累计 `BargeInReason` 计数（`reason_counts`）、Stop 回执；accepted 与物理静音分别记录；无 AEC / 无播放时降级显示。冻结 `schemas/diis-v0.3.schema.ts` 的 `StopReceipt` 签名未改动。

- native：`native/audio-worker/core/playback_control.{h,cpp}`（receipt/状态/事件模型）、`native/audio-worker/cli/playback_control_server.cpp`（0600 UDS 控制面；PipeWire-free E3/demo 会话驱动），编入 `diis_audio_core`。
- TS：`src/playback/control-client.ts`（UDS 客户端）、`src/playback/web-console.ts` + `console.html`（127.0.0.1 HTTP 控制台）、`src/playback/console-cli.ts`（启动器）、`src/playback/stop-cli.ts`（ADR-013 等价本地 CLI 显式停止入口，`npm run playback:stop -- --socket <sock>`，打印三字段回执与同单调时钟 `sent_ns`/`received_ns`）、`src/testing/mocks/mock-playback-control.ts`（Mock 路径与 `--demo`）。
- 目标机真实组合（P6-V8 #77）：`native/audio-worker/cli/barge_in_harness.cpp`（`diis-barge-in-harness`，`DIIS_BUILD_PIPEWIRE_BACKEND=ON`）承载同一套 0600 UDS 协议与真实 PipeWire 播放/采集、截流与外部回采静音采样；E4 入口 `scripts/acceptance/brg-e4.sh`（见 `evidence/p6/EV-BRG-HARNESS-001.md`）。
- `StopReceipt` 三字段来自接受瞬间：`accepted_ns` 为同一单调时钟纳秒（幂等重发返回首次值），`submitted_frontier` 为 stop 接受时设备写游标前沿（账本最后一行 `end_sample`）。物理静音另记 `observed_ns` 并引用 V5 截流/账本计数（`drain_complete_ns`/`discarded_unwritten`/`drain_zero_frames`/`submitted_frames`/`written_frames`/`discarded_stale_frames`/`ledger_identity_ok`），不混入 `accepted_ns`。

## 本地启动


前置：在工作区根目录（已构建 native `build/native`）。

1. 构建 native 目标（如尚未构建）：

```bash
cmake -S native -B build/native -G Ninja
cmake --build build/native --target diis_playback_control_server diis_playback_receipt_tests
```

2. 启动 native 控制面服务（示例为 E3/demo 会话，非 E4 物理测量；真实 audio-worker 组合由 P6 harness 接入）：

```bash
mkdir -p "${DIIS_ROOT:-$PWD}/run"
build/native/audio-worker/diis_playback_control_server \
  --socket "${DIIS_ROOT:-$PWD}/run/playback-control.sock" \
  --tx-id tx-local-1 \
  --aec-health CONVERGED --near-end NEAR_END --gate-reason OK \
  --simulate-frames 20 --written-frames 12
# 输出：LISTENING <socket> tx=<tx-id>
```

降级演示可改为 `--aec-health UNAVAILABLE --near-end UNKNOWN --no-playback`；`--no-cutoff` 可关闭演示截流；`--barge-in-state ARMED|DISARMED|CANDIDATE|STOPPING|SILENT` 可设置状态机状态（`--gate-reason <reason>` 计入 `reason_counts`）。默认 `--simulate-frames 20 --written-frames 12` 使 `submitted_frontier=5760`（12×480 样本），后 8 帧在 stop 后进入 `discarded_unwritten`。

3. 启动本地 Web 控制台并记录 `LISTENING` 输出版本：

```bash
node --experimental-strip-types src/playback/console-cli.ts \
  --socket "${DIIS_ROOT:-$PWD}/run/playback-control.sock" \
  --token-file "${DIIS_ROOT:-$PWD}/run/control.token" --port 0

# 或 npm 入口：
npm run console:web -- \
  --socket "${DIIS_ROOT:-$PWD}/run/playback-control.sock" \
  --token-file "${DIIS_ROOT:-$PWD}/run/control.token" --port 0

# Mock 路径（不连 native，stdout backend=mock）：
npm run console:web -- --demo --token-file "$TMP/control.token" --port 0
```

控制台仅绑定 `127.0.0.1`（`--bind` 传其他值会被拒绝），启动时创建/校验 0600 权限的 token 文件；token 不打印到日志。将 `LISTENING` 中的地址与 token 文件的 token 组合为 `http://127.0.0.1:<port>/?token=<token>` 在浏览器打开（也可在页面内输入 token）。

## 页面验证


手工验证步骤（真实 HTTP 页面 + 真实 native StopReceipt）：

```bash
URL="http://127.0.0.1:<port>/"; TOKEN="$(cat "$DIIS_ROOT/run/control.token")"
curl -s -o /dev/null -w '%{http_code}\n' "${URL}api/status"                 # 401（无 token）
curl -s -H "Authorization: Bearer $TOKEN" "${URL}api/status"                 # 状态快照
curl -s -X POST -H "Authorization: Bearer $TOKEN" \
  -H 'Content-Type: application/json' -d '{}' "${URL}api/stop"               # playback.stop_receipt
curl -s -H "Authorization: Bearer $TOKEN" "${URL}api/status"                 # stop_receipt 已更新，physical_silence 仍 null
# 无头 Chrome 实际渲染（等待页面 JS 拉取状态）：
google-chrome --headless=new --disable-gpu --no-sandbox --virtual-time-budget=2500 \
  --dump-dom "${URL}?token=$TOKEN"
```

页面验收点：AEC 健康度（`id="aec-health"`）、near-end（`id="near-end"`）、门控原因（`id="gate-reason"`）、barge-in 状态机（`id="barge-in-state"`）与 `BargeInReason` 计数（`id="reason-counts"`）、Stop 回执三字段（`id="receipt-tx"`/`receipt-accepted-ns`/`receipt-frontier`）、物理静音独立卡片（`id="physical-silence-card"`，未确认时显示「尚未确认（P6 仅由外部回采确认）」）、显式停止按钮（`id="stop-button"`，来源 `non_voice_confirmation`）。降级状态：`--no-playback --aec-health UNAVAILABLE --near-end UNKNOWN` 时横幅显示「AEC 不可用：仅允许显式停止（explicit_stop_only） · 无播放…」，停止按钮禁用。页面无外部脚本/样式引用。

## 自动测试


- TS 客户端 Mock 路径契约：`npm run test:contract:playback`（`tests/contract/playback-control.test.ts`）——三字段/幂等/单调/事件送达/物理静音独立/畸形回执拒绝/状态 `barge_in_state` 与九枚举 `reason_counts` 严格解析。
- Web 控制台单测：`npm run test:unit`（含 `tests/unit/playback-console.test.ts`）——仅回环绑定、0600 token、真实页面与鉴权 API、降级状态。
- 原生：`npm run test:native`（含 `diis_playback_receipt_tests`）——StopReceipt 接受瞬间/幂等与单调、物理静音独立并引用 V5 截流账本、状态快照降级与事件送达、`barge_in_state` 校验与累计 reason 直方。
- CLI 入口单测：`npm run test:unit`（含 `tests/unit/stop-cli.test.ts`）——真实 UDS 握手、`playback.explicit_stop` reason 透传、三字段回执与单调时钟戳、缺 socket 非零退出。

## 接口与安全边界


- 控制面：UDS 长度前缀 JSON（ADR-008 framing + hello 握手，role `control-cli`），socket/目录 owner-only（0600/0700，`SO_PEERCRED` 校验）。消息：`playback.status`、`playback.explicit_stop`（响应 `playback.stop_receipt`，随后推送 `playback.stop_accepted` 事件信封）、`playback.record_physical_silence`（响应 `playback.physical_silence` + 事件信封）。
- Web API：`GET /`（静态页，无敏感数据）、`GET /api/status`、`POST /api/stop`（均需 `Authorization: Bearer <token>` 或 `X-DIIS-Token`）。`POST /api/stop` 固定以 source `non_voice_confirmation` 调用 `playback.explicit_stop`，不声称物理静音。
- 不做：审批按钮/列表（P11）、DeliveryLedger/`settled()` 结算（P7）、Playwright/重前端构建。E3/demo 服务产出不冒充 E4 物理静音测量（TEST-BRG-007/008 仍由目标机外部回采证据判定）。
- `stop-cli` 为 `playback.explicit_stop` 的等价 CLI 入口（ADR-013），与 Web 控制台 `POST /api/stop` 共用同一 UDS 客户端与 `non_voice_confirmation` 来源；`diis-barge-in-harness` 只接受该协议并记录来源，不合成物理静音（外部回采确认后写 `physical_silence`）。
