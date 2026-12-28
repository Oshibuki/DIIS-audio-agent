# P5-V11 盲听答题表（可懂度评分模板，人工评分环节属 #67）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[说明](#说明) · [评分规则](#评分规则) · [答题表](#答题表) · [汇总区](#汇总区)

## 说明

- 盲包由 `scripts/acceptance/tts-eval-loudnorm-blindpack.py` 自动生成（清单 sha256 `evidence/tts/raw/blind-pack-manifest.json`，样本 160 条，基准文本 40 条 × 候选 4 个：LtVox ltvox-01/02/03（style=1 主测批）与 MeloTTS 离线批）。
- 所有样本已按 docs/21 响度归一（RMS −20 dBFS、峰值 ≤ −1 dBFS；限幅记录见清单 JSON），采样率保留各候选原生值，用支持无损 WAV 的播放器收听。
- 盲序文件位于评测持久盘 `<EVAL_ROOT>/blind/pack/`（不入库）；候选↔文件映射表评分结束前不揭示。
- 本表只做「清晰可懂度」主评分（1–5 整数）；「自然度」为观察项，不设通过线。

## 评分规则

- 1 = 完全听不懂 … 5 = 完全清晰自然易懂（docs/21 §评分方式）。
- 每条至少完整播放一遍再打分；不确定可重听，但最终只填一个整数。
- 主候选可懂度 MOS ≥ 3.5 为音质可接受线；披露各声线最低分与 ≤2 分样本清单，严禁隐藏低分。

## 答题表

| # | 盲听样本编码 | 可懂度(1-5) | 自然度(观察) | 备注 |
|---|---|---|---|---|
| 1 | `23xdsk.wav` |  |  |  |
| 2 | `282b7s.wav` |  |  |  |
| 3 | `2dn6b6.wav` |  |  |  |
| 4 | `2yf2fq.wav` |  |  |  |
| 5 | `389uta.wav` |  |  |  |
| 6 | `39spyd.wav` |  |  |  |
| 7 | `3bqnby.wav` |  |  |  |
| 8 | `3mszmd.wav` |  |  |  |
| 9 | `3z82cp.wav` |  |  |  |
| 10 | `44psa3.wav` |  |  |  |
| 11 | `47vxrt.wav` |  |  |  |
| 12 | `4bw46w.wav` |  |  |  |
| 13 | `4fz8kn.wav` |  |  |  |
| 14 | `4ghyc6.wav` |  |  |  |
| 15 | `4mk8pd.wav` |  |  |  |
| 16 | `4twbx5.wav` |  |  |  |
| 17 | `5a26gp.wav` |  |  |  |
| 18 | `5b9qmd.wav` |  |  |  |
| 19 | `5egn7f.wav` |  |  |  |
| 20 | `5er8u8.wav` |  |  |  |
| 21 | `5p44fr.wav` |  |  |  |
| 22 | `5vskr8.wav` |  |  |  |
| 23 | `62dnct.wav` |  |  |  |
| 24 | `64qp4c.wav` |  |  |  |
| 25 | `69ffse.wav` |  |  |  |
| 26 | `6b26cm.wav` |  |  |  |
| 27 | `6fd5wg.wav` |  |  |  |
| 28 | `6fyh3j.wav` |  |  |  |
| 29 | `6vuwdh.wav` |  |  |  |
| 30 | `7g9v76.wav` |  |  |  |
| 31 | `7krqu6.wav` |  |  |  |
| 32 | `99j7vf.wav` |  |  |  |
| 33 | `9ce35f.wav` |  |  |  |
| 34 | `9guyv2.wav` |  |  |  |
| 35 | `9n86m6.wav` |  |  |  |
| 36 | `9rxp9j.wav` |  |  |  |
| 37 | `9t3k6x.wav` |  |  |  |
| 38 | `9vvgqk.wav` |  |  |  |
| 39 | `9x2846.wav` |  |  |  |
| 40 | `abczcc.wav` |  |  |  |
| 41 | `ad6f8s.wav` |  |  |  |
| 42 | `ae8pdq.wav` |  |  |  |
| 43 | `as9fmc.wav` |  |  |  |
| 44 | `avkbpp.wav` |  |  |  |
| 45 | `b8k7mz.wav` |  |  |  |
| 46 | `bavbaq.wav` |  |  |  |
| 47 | `bewmaz.wav` |  |  |  |
| 48 | `cucz2u.wav` |  |  |  |
| 49 | `cuqu9s.wav` |  |  |  |
| 50 | `d7ghzw.wav` |  |  |  |
| 51 | `d8xjhb.wav` |  |  |  |
| 52 | `da64g8.wav` |  |  |  |
| 53 | `dnwx69.wav` |  |  |  |
| 54 | `dsrqge.wav` |  |  |  |
| 55 | `e93nf4.wav` |  |  |  |
| 56 | `eadazv.wav` |  |  |  |
| 57 | `ee8kww.wav` |  |  |  |
| 58 | `ehmyyz.wav` |  |  |  |
| 59 | `en3rh4.wav` |  |  |  |
| 60 | `epk8sr.wav` |  |  |  |
| 61 | `esezgk.wav` |  |  |  |
| 62 | `f2w67n.wav` |  |  |  |
| 63 | `fcq34r.wav` |  |  |  |
| 64 | `fp4jcr.wav` |  |  |  |
| 65 | `fudyfz.wav` |  |  |  |
| 66 | `fvgrrm.wav` |  |  |  |
| 67 | `g4vr95.wav` |  |  |  |
| 68 | `g6z7cz.wav` |  |  |  |
| 69 | `gfm9yq.wav` |  |  |  |
| 70 | `h573u6.wav` |  |  |  |
| 71 | `h8cv4q.wav` |  |  |  |
| 72 | `hktr97.wav` |  |  |  |
| 73 | `hx6kzb.wav` |  |  |  |
| 74 | `j3rvbb.wav` |  |  |  |
| 75 | `jbdga4.wav` |  |  |  |
| 76 | `jgsz89.wav` |  |  |  |
| 77 | `jjre7y.wav` |  |  |  |
| 78 | `kgybxc.wav` |  |  |  |
| 79 | `kqk8xz.wav` |  |  |  |
| 80 | `kvx4wx.wav` |  |  |  |
| 81 | `m49faj.wav` |  |  |  |
| 82 | `m6kqhm.wav` |  |  |  |
| 83 | `mrbbz8.wav` |  |  |  |
| 84 | `mtt625.wav` |  |  |  |
| 85 | `n2b2kj.wav` |  |  |  |
| 86 | `n2ftxs.wav` |  |  |  |
| 87 | `n9zph4.wav` |  |  |  |
| 88 | `nth3p5.wav` |  |  |  |
| 89 | `p28xy8.wav` |  |  |  |
| 90 | `p28ztz.wav` |  |  |  |
| 91 | `p3gae6.wav` |  |  |  |
| 92 | `p6pa3y.wav` |  |  |  |
| 93 | `pgn6yj.wav` |  |  |  |
| 94 | `pq6w6g.wav` |  |  |  |
| 95 | `pswtc7.wav` |  |  |  |
| 96 | `pt5xxb.wav` |  |  |  |
| 97 | `qbs2rt.wav` |  |  |  |
| 98 | `qguxj5.wav` |  |  |  |
| 99 | `qjd3w8.wav` |  |  |  |
| 100 | `qksca2.wav` |  |  |  |
| 101 | `qnrx48.wav` |  |  |  |
| 102 | `qseqqm.wav` |  |  |  |
| 103 | `rbdxsq.wav` |  |  |  |
| 104 | `rgbvgt.wav` |  |  |  |
| 105 | `rkz65k.wav` |  |  |  |
| 106 | `rndc2e.wav` |  |  |  |
| 107 | `rpagcb.wav` |  |  |  |
| 108 | `rpet2x.wav` |  |  |  |
| 109 | `rq4gpm.wav` |  |  |  |
| 110 | `rzha9v.wav` |  |  |  |
| 111 | `sddgjd.wav` |  |  |  |
| 112 | `seufa8.wav` |  |  |  |
| 113 | `sfqku6.wav` |  |  |  |
| 114 | `sq3mz5.wav` |  |  |  |
| 115 | `suw5br.wav` |  |  |  |
| 116 | `svek98.wav` |  |  |  |
| 117 | `svtwww.wav` |  |  |  |
| 118 | `t7ftym.wav` |  |  |  |
| 119 | `t7u935.wav` |  |  |  |
| 120 | `tbjfhv.wav` |  |  |  |
| 121 | `tczkj9.wav` |  |  |  |
| 122 | `tgqnbj.wav` |  |  |  |
| 123 | `tjgez4.wav` |  |  |  |
| 124 | `trjtzy.wav` |  |  |  |
| 125 | `u3g7rw.wav` |  |  |  |
| 126 | `u6u7gx.wav` |  |  |  |
| 127 | `u7ypz7.wav` |  |  |  |
| 128 | `ujfnc3.wav` |  |  |  |
| 129 | `uq8zaj.wav` |  |  |  |
| 130 | `uqsqrt.wav` |  |  |  |
| 131 | `ux8myt.wav` |  |  |  |
| 132 | `uywr43.wav` |  |  |  |
| 133 | `v3pq3d.wav` |  |  |  |
| 134 | `v3uc3q.wav` |  |  |  |
| 135 | `v5vrsm.wav` |  |  |  |
| 136 | `vk58cb.wav` |  |  |  |
| 137 | `vp7ez4.wav` |  |  |  |
| 138 | `vqtwpf.wav` |  |  |  |
| 139 | `vsjdyj.wav` |  |  |  |
| 140 | `w9u4m3.wav` |  |  |  |
| 141 | `was7sm.wav` |  |  |  |
| 142 | `wbw5pc.wav` |  |  |  |
| 143 | `wdugx6.wav` |  |  |  |
| 144 | `wfuq3m.wav` |  |  |  |
| 145 | `wjazwn.wav` |  |  |  |
| 146 | `wmdxhd.wav` |  |  |  |
| 147 | `xuhz55.wav` |  |  |  |
| 148 | `y2prmk.wav` |  |  |  |
| 149 | `y3337n.wav` |  |  |  |
| 150 | `y8v5kf.wav` |  |  |  |
| 151 | `y9eybw.wav` |  |  |  |
| 152 | `yjpyhu.wav` |  |  |  |
| 153 | `yyr4k7.wav` |  |  |  |
| 154 | `yzgq8y.wav` |  |  |  |
| 155 | `z8asw8.wav` |  |  |  |
| 156 | `zbx4fp.wav` |  |  |  |
| 157 | `zcnx24.wav` |  |  |  |
| 158 | `zew3km.wav` |  |  |  |
| 159 | `zmzq3d.wav` |  |  |  |
| 160 | `zsgyd8.wav` |  |  |  |

## 汇总区

- 听评人（负责人本人，签署位）：＿＿＿＿　签署日期：＿＿＿＿
- 评分已于 2026-12-26 通过 `scripts/acceptance/tts-blind-score.py` 逐条录入并评满 160/160：分数终稿 [raw/blind-scores-final.json](raw/blind-scores-final.json)（sha256 校验记录见汇总）；解盲后数值化汇总（总体/候选×子集 MOS、最低分、≤2 清单与根因起草）回填于 **[blind-mos-summary.md](blind-mos-summary.md)**；选型结论与 docs/21 必含表全集定稿于 **[P5-V12-QUALITY-REPORT.md](P5-V12-QUALITY-REPORT.md)**（`EV-TTS-008`）。
- 解盲按清单 `mapping_sha256` 校验映射表后进行（映射在持久盘 `<EVAL_ROOT>/blind/mapping.json`，不入库）；≤2 分「起草待复听」根因待负责人逐条复听确认，**本表原始评分数字不因根因回填而改动**。
- 本表 160 行逐条留白为原始盲序纸面模板（评分事实源是工具持久化 JSON，非本表）；保留空白行以证明答题表未做事后誊写改动。
