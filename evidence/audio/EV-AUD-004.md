# EV-AUD-004 Hotplug（E4，Profile V per ADR-017）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原始结果](#原始结果) · [结论](#结论)

## 范围

目标机 E4 本机实测（PipeWire 1.6.4，Deepin 25），按 [ADR-017](../../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) 走 **Profile V**：专用虚拟节点 `diis-aud004-vsink`（`pactl load-module module-null-sink sink_name=diis-aud004-vsink sink_properties=device.description=diis-aud004-vsink`），采集绑定其 monitor 端口 `diis-aud004-vsink.monitor`。10 循环「销毁 → 缺席 2.2 s → 同名同参重建」。全程未重启/卸载系统 PipeWire/WirePlumber，未触碰物理 Sink 60/Source 61、RNNoise 节点与预存 `null-sink`（模块 536870916）。一键脚本见 [profile-v-hotplug.sh](../../scripts/acceptance/profile-v-hotplug.sh)，结构化证据见 [EV-AUD-004-profile-v.evidence.json](EV-AUD-004-profile-v.evidence.json)（符合 [hotplug-evidence.schema.json](hotplug-evidence.schema.json)），逐帧原始日志见 `raw/EV-AUD-004-profile-v.jsonl`（不入 git 的二进制 PCM 无，仅描述符）。

## 原始结果

```text
$ cmake -S native -B build/native -G Ninja -DDIIS_BUILD_PIPEWIRE_BACKEND=ON && cmake --build build/native && ctest --test-dir build/native
100% tests passed, 0 tests failed out of 7

$ bash scripts/acceptance/profile-v-hotplug.sh
[T8b] default route snapshot: sink=alsa_output.pci-0000_03_00.6.analog-stereo source=alsa_input.pci-0000_03_00.6.analog-stereo
[capture] {"seconds":"36.002","frames":3580,"discontinuities":12,"gen":11,"xrun":0,"reconnect":10,"dropped":0}
{
  "passed": true,
  "recovered": "10/10",
  "max_recovery_s": 0.0223,
  "generations": [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11],
  "discontinuity_events": 11,
  "old_gen_accepted": 0,
  "residual_nodes": [],
  "route_identical": true,
  "cursor_monotonic": true
}
[T8b] post-check:
  default sink:   alsa_output.pci-0000_03_00.6.analog-stereo
  default source: alsa_input.pci-0000_03_00.6.analog-stereo
  residual nodes: 0
```

逐循环恢复时长（秒，自节点重现到新代首帧）：0.0158, 0.0157, 0.0143, 0.0142, 0.0223, 0.0151, 0.0136, 0.0173, 0.0195, 0.0121（最大 0.0223 ≤ 5）。

## 结论

TEST-AUD-004 **PASS (Profile V per ADR-017)**；**Profile U physical USB: NOT COVERED (no hardware)**。10/10 循环自动恢复、单次最大 0.0223 s ≤ 5 s、旧代帧接受数=0、非预期崩溃=0、默认路由与快照一致、残留 `diis-aud004-*` 节点/模块=0。物理 USB 电气拔插覆盖缺口按 RK-18 保持 Open 并在 P13 披露。
