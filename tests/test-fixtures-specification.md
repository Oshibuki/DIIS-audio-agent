# 测试夹具规范

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[音频夹具](#音频夹具) · [场景夹具](#场景夹具) · [规则](#规则)

## 音频夹具

WAV，s16le，16 kHz 单声道（采集侧）与 48 kHz（设备侧）；附 JSON 清单：fixture_id、sha256、说话人匿名 ID、授权记录、人工转写、起声/止声 sample。

## 场景夹具

| ID | 内容 |
|---|---|
| FX-SINE | 合成正弦与静音，可入库 |
| FX-ECHO | 播放参考与带回声的采集对 |
| FX-BARGE | 播放中插话，标注起声点 |
| FX-ZH | 中文子集，见 [PRD](../docs/01-PRODUCT-REQUIREMENTS.md) |
| FX-EVT | 重复、乱序、旧 epoch 事件序列 |
| FX-LIVE | 脱敏的 Provider 消息帧回放 |

## 规则

含人声夹具默认不入 Git、不上传；两条语音路线使用相同夹具与版本；归一化脚本随夹具版本化。
