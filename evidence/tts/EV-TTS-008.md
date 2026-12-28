# EV-TTS-008 P5-V12 负责人人工盲听 MOS 回收与解盲归档（#67，非 TEST ID，人工口径）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [规程执行](#规程执行) · [原始结果](#原始结果) · [低分根因口径](#低分根因口径) · [结论](#结论)

## 范围

工单 #67（P5-V12）的**人工盲听评分回收**证据记录：项目负责人本人对 P5-V11 备料盲包（160 条 = 基准文本 40 × 候选 4）逐条盲听录入「清晰可懂度」1–5 整数分，评满后经校验解盲归档，并据负责人裁决收口 OQ-12 TTS 侧选型。**全部为人工/E4 侧证据口径，与 E3（CI/沙箱）分道**：本记录不含任何 E3 数字，也不构成 `TEST-TTS-001..007` 任何判据（音质/主观评估证据，docs/21 §测试到证据的映射「非 Test ID 评估证据」行）。自然度观察项本轮未录入（docs/21 允许项，不作结论依据）。

## 环境

目标机（同 [EV-TTS-001](EV-TTS-001.md)/[EV-TTS-003](EV-TTS-003.md) 口径）：Deepin 25 / x86_64 / PipeWire 1.6.4；盲听素材为 P5-V11 响度归一批（RMS −20 dBFS、峰值 ≤−1 dBFS，脚本 `scripts/acceptance/tts-eval-loudnorm-blindpack.py` SHA-256 `8c98b0f7a6b664f2…`，限幅记录 ltvox-01 soft-limit 1/40、其余候选 0/40；采样率保留各候选原生值：LtVox 16 kHz、MeloTTS 44.1 kHz）。评分工具 `scripts/acceptance/tts-blind-score.py`（pw-play 优先、回退 aplay，评分阶段映射防火墙见 `lifecycle/P5/02` §P5-V12 工具切片）。素材 WAV 与映射表全部留持久盘 `<EVAL_ROOT>/blind/`，不入库。

## 规程执行

1. 盲包 160 条（盲序 codes sha256 `b14df5db2523fa97bacbf15e82ffc2f3f8136ec6464d44215b8d8d0f0fcc9877`）按随机顺序逐条播放，听评全程只见盲码与文本，不显示候选。
2. 负责人逐条录入可懂度整数分，进度实时落盘 `<EVAL_ROOT>/blind/scores/scores.json`（sha256 `28bf03c97b73d94364ef267f3695f41dc699adcd4dbda9d1ec5e8062cae232fc`）；**评满 160/160**。
3. 解盲前校验：盲序 sha256 一致、`mapping.json` sha256 `9f95b33362963b670f49c1def6377a29b22ee803cace5d6bb628182581a67f67` 一致后揭示映射；分数终稿入库 [raw/blind-scores-final.json](raw/blind-scores-final.json)，解盲汇总由工具生成 [blind-mos-summary.md](blind-mos-summary.md)。
4. AI 不编造、不代评：本记录所有分数均来自负责人键入的持久化终稿；汇总数字与终稿 JSON 可复算一致（`blind-mos-summary.md` §盲序与数据校验）。

## 原始结果

| 候选（style） | n | 可懂度 MOS | 最低分 | ≤2 分条数 | 子集最低短板 |
|---|---|---|---|---|---|
| ltvox-01（s1） | 40 | 3.55 | 1 | 9 | mix 3.00（min 1） |
| ltvox-02（s1） | 40 | 3.77 | 1 | 7 | mix 2.50（min 1） |
| ltvox-03（s1） | 40 | **4.40** | 2 | 2 | num/proper min 2（均值均 ≥4.30） |
| melotts（sid=0） | 40 | 3.90 | 1 | 5 | proper 3.10（min 1） |

- 候选×子集全矩阵、23 条 ≤2 清单与逐条根因（起草口径）：[blind-mos-summary.md](blind-mos-summary.md)。
- docs/21 §盲听规程可接受线：主候选选定声线可懂度 MOS ≥ 3.5。数据事实：四个候选总体 MOS 均 ≥3.5；ltvox-03 为最高且低分密度最低（2/40）。**达标结论的选型裁决归项目负责人**（DEC-P5-010）。

## 低分根因口径

23 条 ≤2 分样本的根因列由 #67 定稿人按「文本模式（英文词/多音字/数字长串/专名）＋同句 style=1 参考 CER 对照」**起草**，逐条标注「起草待复听」，待负责人复听确认后转正；**分数一律未改动**。起草统计（主因四类）：多音字/同音近音误读 11、英文词发音问题 7、句末/句中漏读顿挫 5、数字/量词语义混淆 1。其中 4 条（`qksca2`/`gfm9yq`/`5b9qmd`/`rq4gpm`）呈「CER≈0 而人评 ≤2」形态——字母拼读可被 ASR 拼回、声调/同音层不分字——作为裁判 ASR 底噪的直接旁证，支持 docs/21 §原则3「CER 不得单独作可懂度判据」。

## 结论

- **负责人裁决（2026-12-26，登记 [DEC-P5-010](../../lifecycle/P5/04-DEVIATIONS-AND-DECISIONS.md)，逐字执行）**：0.3 阶段主推荐声线 **`ltvox-03`**（style=1 natural，实时链路 `LtVoxEngine` 服务）；**MeloTTS 定位 P10 备用切换候选**（不进 P5 实时链路）。
- OQ-12 TTS 侧收口论述、docs/21 必含表全集（含 style 0/2/3 CER 补跑）与缺口披露见定稿 [P5-V12-QUALITY-REPORT.md](P5-V12-QUALITY-REPORT.md)。
- 非商业研究范围声明：LtVox 权重训练语料含 AISHELL-3（CC BY-NC-ND 4.0），本证据与报告仅限本机非商业研究（ADR-010 / RK-04）；MeloTTS 包 MIT。

**证据完整性**：音频/映射不入库；仓内仅分数终稿 JSON、解盲汇总与本文本记录；无 E3/Fake 数字混入；低分全披露未四舍五入。
