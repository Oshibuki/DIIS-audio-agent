"""ARCHIVED one-shot skeleton generator (already executed for the 0.3.0 import, commit 4b4d514).
Re-running overwrites docs/10, docs/11, tests/, lifecycle/P*/00-06, templates/ with hardcoded initial states.
Requires --force-bootstrap-overwrite and only runs for deliberate full-skeleton reconstruction.
"""
import sys,os
if "--force-bootstrap-overwrite" not in sys.argv:
    sys.exit("REFUSED: scripts/bootstrap/generate.py 是一次性骨架生成器且已执行完毕。重跑会覆盖 Roadmap、lifecycle、测试矩阵与模板的当前状态。如需重建空骨架须显式传 --force-bootstrap-overwrite。")
root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
os.chdir(root)
sys.path.insert(0, os.path.join(root, "scripts")); from _data import *
def w(p,s):
    os.makedirs(os.path.dirname(p) or '.',exist_ok=True); open(p,'w').write(s)
def bl(xs): return "".join(f"- {x}\n" for x in xs)
def cb(xs): return "".join(f"- [ ] {x}\n" for x in xs)
def tests(n): return [t for t in TESTS if t['p']==n]
def tids(n): return ", ".join(t['id'] for t in tests(n)) or ("文档审查（无独立 Test ID）" if n<2 else "全量回归（全部 TEST-*）")
def meta(n,task,cm="N/A"):
    return f"| 字段 | 值 |\n|---|---|\n| 项目版本 | 0.3.0 |\n| 阶段编号 | P{n} |\n| 创建日期 | 2026-12-25 |\n| 最后更新时间 | 2026-12-25 |\n| 执行者 | {'未指派'} |\n| 关联任务 | {task} |\n| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |\n| 关联测试 | {tids(n)} |\n| 相关 Commit | {cm} |\n"
# Roadmap
r="# Roadmap 与 WBS\n阶段严格串行门禁；前置未通过不得进入后续阶段（例外须书面批准并记入偏差）。当前所有阶段状态：**未开始**。\n## 总览\n```mermaid\nflowchart LR\n  "+" --> ".join(f"P{i}" for i in range(14))+"\n```\n| 阶段 | 名称 | 依赖 | 状态 |\n|---|---|---|---|\n"
r+="".join(f"| P{p['n']} | {p['name']} | {p['deps']} | 未开始 |\n" for p in PHASES)
for p in PHASES:
    n=p['n']
    r+=f"## P{n} {p['name']}\n| 项 | 内容 |\n|---|---|\n| Goal | {p['goal']} |\n| Inputs | {p['inputs']} |\n| Dependencies | {p['deps']} |\n| Tasks (WBS) | "+"；".join(f"P{n}.{i+1} {t}" for i,t in enumerate(p['tasks']))+f" |\n| Deliverables | {'；'.join(p['deliv'])} |\n| Risks | {p['risk']} |\n| Acceptance Criteria | {'；'.join(p['accept'])} |\n| Automated Tests | {p['auto']} |\n| Device Tests | {p['dev']} |\n| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过 |\n| Handoff | [P{n} Handoff](../lifecycle/P{n}/06-NEXT-PHASE-HANDOFF.md) |\n"
w('docs/10-ROADMAP-AND-WBS.md',r)
# Acceptance spec
a="# 验收测试规范\n状态只能是 PLANNED、NOT RUN、BLOCKED、FAIL、PASS。当前**全部为 PLANNED**。Mock 冒烟（SMOKE-*）不计入验收。阈值标 Proposed 的须在对应阶段实测前冻结，冻结后不得为通过而放宽。\n## 通用约定\n环境：阶段报告须记录硬件、内核、包版本、配置哈希、夹具版本。Evidence ID 格式 `EV-<域>-<序号>`。设备项须 E4。\n"
dom={"CON":"Contract","AUD":"Audio","ASR":"ASR","TTS":"TTS","BRG":"Barge-in","DLV":"Delivery","LIVE":"Gemini","SW":"Provider Switching","AGT":"Agent","RES":"Resource","SEC":"Security"}
for k,v in dom.items():
    a+=f"## {v}\n"
    for t in [x for x in TESTS if x['id'].split('-')[1]==k]:
        a+=f"### {t['id']} {t['goal']}\n| 项 | 内容 |\n|---|---|\n| 目标 | {t['goal']} |\n| 前置条件 | {t['pre']} |\n| 环境 | {'目标设备' if t['dev'] else 'CI/开发机'}（P{t['p']}） |\n| 操作步骤 | {t['steps']} |\n| 预期结果 | {t['exp']} |\n| 量化通过条件 | {t['th']} |\n| 自动化方式 | {'脚本采集指标，人工复核证据' if t['dev'] else '自动化测试（CI）'} |\n| 设备测试要求 | {'必须（E4）' if t['dev'] else '不要求'} |\n| 结果状态 | PLANNED |\n| Evidence ID | 待分配 |\n"
w('docs/11-ACCEPTANCE-TEST-SPECIFICATION.md',a)
m="# 验收测试矩阵\n详情见 [验收规范](../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)。\n## 矩阵\n| Test ID | 阶段 | 目标 | 设备 | 状态 | Evidence |\n|---|---|---|---|---|---|\n"+"".join(f"| {t['id']} | P{t['p']} | {t['goal']} | {'是' if t['dev'] else '否'} | PLANNED | — |\n" for t in TESTS)
w('tests/acceptance-test-matrix.md',m)
w('tests/contract-test-plan.md',"# 契约测试计划\n## 范围\nTEST-CON-001..009，对每个 Provider 实现（含 Mock 与真实 Adapter）运行同一套件。\n## 方法\n- 类型检查：`npx tsc -p .`。\n- Schema：每种事件至少一个合法样本与一个非法样本。\n- 行为：生命周期、取消、幂等、epoch、背压、能力声明与实际行为一致。\n- 故障注入：连接失败、超时、迟到事件、重复事件、慢消费者。\n## 现状\n[contract-smoke.ts](../examples/contract-smoke.ts) 仅为起点（SMOKE-001..010），P2 须扩展为正式套件并支持故障注入（现有 Mock 仅 Realtime 支持连接失败注入）。\n## 通过条件\n见 [验收规范](../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)。\n")
w('tests/test-fixtures-specification.md',"# 测试夹具规范\n## 音频夹具\nWAV，s16le，16 kHz 单声道（采集侧）与 48 kHz（设备侧）；附 JSON 清单：fixture_id、sha256、说话人匿名 ID、授权记录、人工转写、起声/止声 sample。\n## 场景夹具\n| ID | 内容 |\n|---|---|\n| FX-SINE | 合成正弦与静音，可入库 |\n| FX-ECHO | 播放参考与带回声的采集对 |\n| FX-BARGE | 播放中插话，标注起声点 |\n| FX-ZH | 中文子集，见 [PRD](../docs/01-PRODUCT-REQUIREMENTS.md) |\n| FX-EVT | 重复、乱序、旧 epoch 事件序列 |\n| FX-LIVE | 脱敏的 Provider 消息帧回放 |\n## 规则\n含人声夹具默认不入 Git、不上传；两条语音路线使用相同夹具与版本；归一化脚本随夹具版本化。\n")
# lifecycle
names=["00-PHASE-PLAN","01-INPUT-AND-DEPENDENCIES","02-IMPLEMENTATION-LOG","03-TEST-REPORT","04-DEVIATIONS-AND-DECISIONS","05-PHASE-ACCEPTANCE","06-NEXT-PHASE-HANDOFF"]
for p in PHASES:
    n=p['n']; task="; ".join(f"P{n}.{i+1}" for i in range(len(p['tasks'])))
    nxt=f"P{n+1}" if n<13 else "运维"
    body={
    names[0]:f"## 目标\n{p['goal']}\n## 任务\n"+cb(p['tasks'])+"## 交付物\n"+cb(p['deliv'])+f"## 风险\n{p['risk']}\n## 本阶段文档\n{p['docs']}\n",
    names[1]:f"## 输入\n{p['inputs']}\n## 依赖\n{p['deps']}\n## Entry Criteria\n- [ ] 前置阶段验收记录为通过（P0 无前置）\n- [ ] 输入可访问且版本已记录\n- [ ] 所需授权（下载、上传、sudo、系统配置）已获书面批准或确认不需要\n## 审查结果\nNOT RUN\n",
    names[2]:"## 记录\n本阶段尚未开始。\n| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |\n|---|---|---|---|---|---|\n| N/A | N/A | N/A | N/A | N/A | N/A |\n",
    names[3]:f"## 自动化测试\n{p['auto']}\n## 设备测试\n{p['dev']}\n## 结果\n| Test ID | 状态 | Evidence ID | 备注 |\n|---|---|---|---|\n"+("".join(f"| {t['id']} | NOT RUN | N/A | |\n" for t in tests(n)) or "| N/A | NOT RUN | N/A | 文档审查类阶段或全量回归 |\n"),
    names[4]:"## 偏差与决策\n| ID | 偏差 | 原因 | ADR | 批准人 |\n|---|---|---|---|---|\n| N/A | 无记录（阶段未开始） | N/A | N/A | N/A |\n",
    names[5]:"## Acceptance Criteria\n"+cb(p['accept'])+"## Exit Criteria\n- [ ] 上述条件全部有证据\n- [ ] [Documentation Gate](../PHASE-GATES.md) 十项通过\n## 结论\nNOT RUN（未验收）\n",
    names[6]:f"## 交接给 {nxt}\n状态：未生成实际交接内容。\n| 项 | 内容 |\n|---|---|\n| 已完成 | N/A |\n| 未完成与已知问题 | N/A |\n| 下阶段输入 | "+(PHASES[n+1]['inputs'] if n<13 else "运维手册、Known Issues")+" |\n| 更新清单 | README、Roadmap、Document Index、Traceability、Evidence Ledger、Open Questions、ADR Index |\n"}
    for k in names:
        w(f'lifecycle/P{n}/{k}.md',f"# P{n} {p['name']} — {k[3:].replace('-',' ').title()}\n## 元数据\n"+meta(n,task)+body[k])
mx="# Document Lifecycle Matrix\n每阶段目录含 00–06 七份标准文档。未来阶段文件仅为计划/模板。\n## 矩阵\n| 阶段 | 生成或更新的专题文档 | 时机 | 责任 |\n|---|---|---|---|\n"+"".join(f"| [P{p['n']}](P{p['n']}/00-PHASE-PLAN.md) | {p['docs']} | 设计类在实现前；报告类在测试后 | 阶段负责人 + 技术文档负责人 |\n" for p in PHASES)
mx+="## 标准文档时机\n| 文件 | 生成/更新时机 |\n|---|---|\n| 00、01 | 开工前 |\n| 02、04 | 每次改动当日 |\n| 03 | 每次测试执行后 |\n| 05 | Exit 评审 |\n| 06 | 验收通过后、下阶段开工前 |\n"
w('lifecycle/DOCUMENT-LIFECYCLE-MATRIX.md',mx)
g="# Phase Gates\n## Documentation Gate（每阶段）\n"+cb(["交付文件齐全","必填字段无缺失","接口与代码一致","Test ID 真实存在","测试状态有证据","无未记录的架构变化","技术资料未过期","文档链接有效","Roadmap 已更新","下阶段 Handoff 完成"])+"## 各阶段 Entry / Exit\n| 阶段 | Entry | Exit |\n|---|---|---|\n"+"".join(f"| P{p['n']} | 依赖：{p['deps']}；输入就绪 | {'；'.join(p['accept'])} |\n" for p in PHASES)
w('lifecycle/PHASE-GATES.md',g)
# prompts
for p in PHASES:
    n=p['n']
    extra={0:"全程只读。禁止在现有仓库内创建任何文件；报告写到独立目录。建议命令：`uname -a`、`cat /etc/os-release`、`pipewire --version`、`wpctl status`、`pw-dump`、`lscpu`、`free -h`、`git -C <repo> status`。不要录音。",
      3:"使用独立的 PipeWire 流；不得修改系统 PipeWire 配置。",6:"加载 echo-cancel 模块或改系统音频配置须先获批准；AEC 选型按 OQ-07 做对比。",
      9:"开始前重新核对 docs/07 的每一条来源（模型与接口变化快）。真实调用前须获得上传音频与费用授权；否则标 BLOCKED。",
      11:"真实 Agent 只在一次性工作区执行经批准的低风险任务；禁止 bypassPermissions。"}.get(n,"")
    w(f"prompts/{p['prompt']}.md",f"# P{n} Coding Agent Prompt：{p['name']}\n## 使用方式\n先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。\n## 必读\n[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P{n} Plan](../lifecycle/P{n}/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P{n}/01-INPUT-AND-DEPENDENCIES.md)"+(f"、[P{n-1} Handoff](../lifecycle/P{n-1}/06-NEXT-PHASE-HANDOFF.md)" if n else "")+f"。\n## 目标\n{p['goal']}。\n## 前置检查\n依赖：{p['deps']}。若前置未验收，停止并报告 BLOCKED。\n## 任务（按序，一次一个验收目标）\n"+"".join(f"{i+1}. {t}\n" for i,t in enumerate(p['tasks']))+f"## 交付物\n"+bl(p['deliv'])+(f"## 特别约束\n{extra}\n" if extra else "")+f"## 验收\n"+bl(p['accept'])+f"测试：{tids(n)}。\n## 结束动作\n填写 lifecycle/P{n}/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。\n")
# traceability
def ids(s):
    out=[]
    for x in s.split(','): out.append("TEST-"+x)
    return ", ".join(out)
t="# 需求追踪矩阵\n本表是需求清单的权威来源。Implementation 与 Evidence 在实现前为 TBD。\n## 矩阵\n| Requirement | 描述 | Module | Interface | Implementation | Test | Evidence | Status |\n|---|---|---|---|---|---|---|---|\n"+"".join(f"| {r[0]} | {r[1]} | {r[2]} | {r[3]} | TBD | {ids(r[4])} | TBD | PLANNED |\n" for r in REQS)
w('traceability/REQUIREMENT-TRACEABILITY.md',t)
# templates
T={"PHASE-PLAN":("目标,范围与非范围,任务分解,交付物,依赖与授权,风险,Acceptance Criteria",None),
"IMPLEMENTATION-LOG":("改动记录",'日期,任务,文件,原因,影响,Commit'),
"TEST-REPORT":("环境与版本,结果,失败与阻塞分析",'Test ID,状态,实测值,Evidence ID,备注'),
"PHASE-ACCEPTANCE":("验收条件核对,Documentation Gate,遗留项,结论与签字",'条件,结果,证据'),
"HANDOFF":("已完成,未完成与已知问题,环境状态,下阶段第一步,需要人决定的事项",None),
"ADR":("状态,背景,问题,决策,替代方案,优点,缺点,接口影响,迁移策略,验收要求",None),
"EVIDENCE-RECORD":("Evidence ID,阶段与测试,来源与等级,时间与环境,操作步骤,原始结果,结论与可信度",None),
"RISK-REGISTER":("风险清单",'ID,描述,可能性,影响,缓解,负责人,状态'),
"TRACEABILITY-MATRIX":("矩阵",'Requirement,Interface,Implementation,Test,Evidence,Status'),
"RELEASE-NOTES":("版本与日期,新增,变更与不兼容,修复,Known Issues,验证范围与未验证项,升级与回滚",None)}
for k,(secs,cols) in T.items():
    s=f"# {k} 模板\n## 元数据\n| 字段 | 值 |\n|---|---|\n"+"".join(f"| {f} | <填写> |\n" for f in ["项目版本","阶段编号","文档版本","创建日期","最后更新时间","执行者","文档状态","关联任务","关联 ADR","关联测试","相关 Commit"])
    for i,h in enumerate(secs.split(',')):
        s+=f"## {h}\n"
        if i==0 and cols or (cols and h in("结果","验收条件核对")):
            c=cols.split(','); s+="| "+" | ".join(c)+" |\n|"+"---|"*len(c)+"\n| "+" | ".join(["N/A"]*len(c))+" |\n"
        else: s+="<填写；无数据写 N/A 或 NOT RUN>\n"
    w(f'templates/{k}-TEMPLATE.md',s)
