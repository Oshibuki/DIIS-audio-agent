# P5-V12 盲听 MOS 解盲汇总（工具生成数据事实）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[说明](#说明) · [校验](#盲序与数据校验) · [总体 MOS](#总体-mos) · [候选×子集](#候选--子集-mos) · [不可懂清单](#不可懂清单2-分) · [达标线事实](#达标线事实) · [汇总区回填](#汇总区回填)

## 说明

- 分数全部来自负责人本人逐条盲听录入（`scripts/acceptance/tts-blind-score.py`，docs/21 §评分方式：1=完全听不懂…5=完全清晰自然易懂；自然度为观察项不设线）。
- 盲包 160 条（基准文本 40 × 候选 4），评满 160 条后按仓内清单解盲。
- 本文件只陈述数据事实；主推荐声线与 OQ-12 选型结论归 #67 定稿人，工具不代做结论。

## 盲序与数据校验

- 盲序 codes sha256：`b14df5db2523fa97bacbf15e82ffc2f3f8136ec6464d44215b8d8d0f0fcc9877`（校验一致）
- mapping.json sha256：`9f95b33362963b670f49c1def6377a29b22ee803cace5d6bb628182581a67f67`（解盲前校验一致）
- 分数持久盘文件 `<EVAL_ROOT>/blind/scores/scores.json` sha256：`28bf03c97b73d94364ef267f3695f41dc699adcd4dbda9d1ec5e8062cae232fc`
- 仓内分数终稿：[raw/blind-scores-final.json](raw/blind-scores-final.json)

## 总体 MOS

| 候选 | 可懂度 MOS | 样本数 | 最低分 | ≤2 分数 | 自然度（观察） |
|---|---|---|---|---|---|
| ltvox-01 | 3.55 | 40 | 1 | 9 | — |
| ltvox-02 | 3.77 | 40 | 1 | 7 | — |
| ltvox-03 | 4.40 | 40 | 2 | 2 | — |
| melotts | 3.90 | 40 | 1 | 5 | — |

## 候选 × 子集 MOS

| 候选 | base | num | mix | proper |
|---|---|---|---|---|
| ltvox-01 | 3.70 (n=10, min=2) | 3.60 (n=10, min=2) | 3.00 (n=10, min=1) | 3.90 (n=10, min=2) |
| ltvox-02 | 4.20 (n=10, min=3) | 4.40 (n=10, min=3) | 2.50 (n=10, min=1) | 4.00 (n=10, min=1) |
| ltvox-03 | 4.30 (n=10, min=3) | 4.30 (n=10, min=2) | 4.30 (n=10, min=3) | 4.70 (n=10, min=2) |
| melotts | 4.40 (n=10, min=3) | 4.10 (n=10, min=1) | 4.00 (n=10, min=3) | 3.10 (n=10, min=1) |

单元格格式：均值 (n=评分数, min=最低分)。docs/21 要求各声线最低分与≤2 分样本清单如实披露，严禁隐藏低分或把均值凑到 3.5。

## 不可懂清单（≤2 分）

| 盲码 | 候选 | item_id | 子集 | 可懂度 | 自然度 | 文本（截 24 字） | 备注 |
|---|---|---|---|---|---|---|---|
| `hktr97` | ltvox-01 | tts-base-005 | base | 2 | — | 晚上想吃火锅，你问问他们也来不来。 | 待填根因 |
| `epk8sr` | ltvox-01 | tts-base-007 | base | 2 | — | 钥匙放在门口鞋柜的第二层，你走的时候顺手带走。 | 待填根因 |
| `qksca2` | ltvox-01 | tts-mix-006 | mix | 1 | — | 每个 request 都要落日志，请求编号别忘了 | 待填根因 |
| `gfm9yq` | ltvox-01 | tts-mix-020 | mix | 1 | — | 这个 task 的优先级比较高，先跑它再说。 | 待填根因 |
| `n9zph4` | ltvox-01 | tts-mix-028 | mix | 2 | — | 这段音频的 quality 还需要人工再听一遍。 | 待填根因 |
| `7krqu6` | ltvox-01 | tts-mix-029 | mix | 2 | — | 把 provider 换掉以后，接口参数基本没动 | 待填根因 |
| `3bqnby` | ltvox-01 | tts-num-002 | num | 2 | — | 会议改到了明天上午九点半，你可别迟到。 | 待填根因 |
| `5b9qmd` | ltvox-01 | tts-proper-002 | proper | 2 | — | 重庆的夏天特别热，朋友劝我秋天再去。 | 待填根因 |
| `6fd5wg` | ltvox-01 | tts-proper-014 | proper | 2 | — | 单先生家在单县老家，他平时很少出门。 | 待填根因 |
| `62dnct` | ltvox-02 | tts-mix-006 | mix | 2 | — | 每个 request 都要落日志，请求编号别忘了 | 待填根因 |
| `4fz8kn` | ltvox-02 | tts-mix-013 | mix | 2 | — | 识别服务要把每个 segment 的边界处理干净 | 待填根因 |
| `6b26cm` | ltvox-02 | tts-mix-016 | mix | 1 | — | 服务的 response 平均延迟降到了三百毫秒 | 待填根因 |
| `kvx4wx` | ltvox-02 | tts-mix-018 | mix | 2 | — | 生成 output 之前要先做一遍完整性检查。 | 待填根因 |
| `5egn7f` | ltvox-02 | tts-mix-020 | mix | 2 | — | 这个 task 的优先级比较高，先跑它再说。 | 待填根因 |
| `en3rh4` | ltvox-02 | tts-mix-029 | mix | 2 | — | 把 provider 换掉以后，接口参数基本没动 | 待填根因 |
| `69ffse` | ltvox-02 | tts-proper-004 | proper | 1 | — | 他把接口重新做了重载，老版本的调用方还能接着用。 | 待填根因 |
| `qjd3w8` | ltvox-03 | tts-num-021 | num | 2 | — | 这座桥全长两千四百六十八米，主跨一千一百米。 | 待填根因 |
| `yzgq8y` | ltvox-03 | tts-proper-004 | proper | 2 | — | 他把接口重新做了重载，老版本的调用方还能接着用。 | 待填根因 |
| `jbdga4` | melotts | tts-num-015 | num | 2 | — | 高铁还有二十六分钟到站，我们先去检票口排队。 | 待填根因 |
| `f2w67n` | melotts | tts-num-023 | num | 1 | — | 比赛门票分三档，最低二百八十元，最贵六百八十八元 | 待填根因 |
| `rq4gpm` | melotts | tts-proper-001 | proper | 1 | — | 银行行长今天上午要去总部开会。 | 待填根因 |
| `h573u6` | melotts | tts-proper-004 | proper | 1 | — | 他把接口重新做了重载，老版本的调用方还能接着用。 | 待填根因 |
| `rpagcb` | melotts | tts-proper-018 | proper | 1 | — | 他把琴弦调低了一个调，唱起来舒服多了。 | 待填根因 |

「待填根因」行由 #67 定稿人复听后回填。

## 达标线事实

- ltvox-01（LtVox 主候选之一）：可懂度 MOS 3.55，对照 3.5 线 → **数据事实：达标**（选型结论归 #67 定稿人）。
- ltvox-02（LtVox 主候选之一）：可懂度 MOS 3.77，对照 3.5 线 → **数据事实：达标**（选型结论归 #67 定稿人）。
- ltvox-03（LtVox 主候选之一）：可懂度 MOS 4.40，对照 3.5 线 → **数据事实：达标**（选型结论归 #67 定稿人）。
- melotts（第二候选）：可懂度 MOS 3.90，对照 3.5 线 → **数据事实：达标**（选型结论归 #67 定稿人）。

## 汇总区回填

- 听评人：＿＿＿＿（负责人本人）　日期：＿＿＿＿
- 对应答题表：[blind-answer-sheet.md](blind-answer-sheet.md) 汇总区；本 md 为其解盲后数值化回填。
- 原始样本与映射留在持久盘 `<EVAL_ROOT>/blind/`（不入库）；仓内仅本汇总与分数终稿 JSON，无音频。
