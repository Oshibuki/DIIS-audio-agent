# EV-CON-012 P2 故障注入、配置路径与 IPC 补充单测

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原始结果](#原始结果)

## 范围

对应 P2 门禁「Mock 支持故障注入」与 P2.1 配置路径解析器 / UDS IPC 单测；等级 E3。统一 `FaultInjectionConfig` 覆盖延迟、超时、丢帧、崩溃、部分结果、迟到事件、乱序 epoch、重复幂等键、慢消费者、连接失败；路径解析器覆盖相对路径、白名单变量展开、`search_path` + `X_OK`、`realpath` 越界拒绝、禁 `/tmp`、禁硬编码用户名；IPC 帧编解码覆盖半包/粘包与 `schema_revision=1` 握手。

## 原始结果

```text
✔ 路径展开：仅白名单变量，~ / ${HOME} / ${DIIS_ROOT}
✔ resolvePortablePath：相对路径、realpath 越界拒绝、禁 /tmp、禁硬编码用户名
✔ resolveCommand：search_path 裸名查找与 X_OK 校验，禁 npx
✔ Agent Profile 与主配置校验
✔ 故障注入：fail_connect 五类 Provider 均报 UNAVAILABLE
✔ 故障注入：超时与延迟
✔ 故障注入：崩溃（crash_on）
✔ 故障注入：丢帧、部分结果、慢消费者背压、重复幂等键
```
