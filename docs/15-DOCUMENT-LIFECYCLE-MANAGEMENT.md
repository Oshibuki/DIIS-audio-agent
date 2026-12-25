# 文档生命周期管理

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[十五类文档](#十五类文档) · [阶段闭环](#阶段闭环) · [状态词汇](#状态词汇) · [Documentation Gate](#documentation-gate) · [阶段结束必更新](#阶段结束必更新) · [Evidence 规则](#evidence-规则)

## 十五类文档

| 类别 | 代表文件 | 生成阶段 | 更新责任 |
|---|---|---|---|
| 项目定义 | README | P0 前 | 技术文档负责人 |
| 需求 | docs/01 | P1 | 架构师 |
| 研究与证据 | docs/02、13、evidence/ | P0 起持续 | 各阶段执行者 |
| 架构设计 | docs/04-08、adr/ | P1 起 | 架构师 |
| 接口契约 | docs/03、schemas/ | P1-P2 | 架构师 |
| 阶段计划 | Pxx/00、01 | 阶段开始 | 阶段负责人 |
| 实施记录 | Pxx/02、04 | 每次改动 | Coding Agent |
| 测试规范 | docs/11、tests/ | P1，各阶段细化 | QA |
| 测试报告 | Pxx/03 | 测试执行后 | QA |
| 性能测量 | evidence/performance | P4 起，P12 汇总 | DevOps |
| 安全 | docs/12 | P1，P11、P13 复审 | 安全负责人 |
| 部署运维 | P13 生成 | P13 | DevOps |
| 用户文档 | P13 生成 | P13 | 文档负责人 |
| 发布 | Release Notes | P13 | 发布负责人 |
| 交接 | Pxx/06 | 阶段结束 | 阶段负责人 |

时机矩阵见 [DOCUMENT-LIFECYCLE-MATRIX](../lifecycle/DOCUMENT-LIFECYCLE-MATRIX.md)，门禁见 [PHASE-GATES](../lifecycle/PHASE-GATES.md)。

## 阶段闭环

Phase Plan → Input Review → Implementation → Log → Automated Tests → Device Tests → Evidence → Documentation Gate → Acceptance → Handoff。未过 Exit Criteria 不得标记 Completed。

## 状态词汇

文档：Draft、Template、Planned、In Review、Approved、Superseded。测试：仅 PLANNED、NOT RUN、BLOCKED、FAIL、PASS。

## Documentation Gate

1 交付齐全；2 必填字段无缺；3 接口与代码一致；4 Test ID 真实存在；5 测试状态有证据；6 无未记录架构变化；7 外部资料未过期（超过 90 天或模型变更须复查；Gemini 每阶段开始复查）；8 链接有效；9 Roadmap 已更新；10 Handoff 完成。

## 阶段结束必更新

README、Roadmap、Document Index、Traceability Matrix、Evidence Ledger、Open Questions、ADR Index、下一阶段 Handoff。聊天记录不是知识来源。

## Evidence 规则

E0 假设；E1 官方文档/声明；E2 源码静态证据；E3 自动化测试；E4 目标设备实测。E1/E2 不得代替 E4。记录格式见 [模板](../templates/EVIDENCE-RECORD-TEMPLATE.md)。
