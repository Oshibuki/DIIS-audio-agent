"""给手写文档补版本/状态/目录，并生成文档索引与文档追踪。"""
import re,glob,os,datetime
DOC_DIRS=('docs/','adr/','lifecycle/','evidence/','tests/','traceability/','templates/','prompts/')
def in_scope(f):
    if f.startswith('docs/agents/') or f.startswith('.workbuddy-ai/') or f.startswith('.venv/'):
        return False
    return f.startswith(DOC_DIRS) or f in ('README.md','CHANGELOG.md','CODING_STANDARDS.md')
files=sorted(f for f in glob.glob('**/*.md',recursive=True) if in_scope(f))
gen={'docs/00-DOCUMENT-INDEX.md','traceability/DOCUMENT-TRACEABILITY.md'}
files=sorted(set(files)|gen)
def status(f):
    if f.startswith('templates/'): return "Template"
    if f.startswith('lifecycle/P') and '/P' in f: return "Planned"
    if f.startswith('adr/') and 'INDEX' not in f: return "见“状态”节"
    return "Draft"
def title(f):
    return open(f).readline().lstrip('# ').strip() if os.path.exists(f) else os.path.basename(f)
def owner(f):
    m=re.match(r'lifecycle/(P\d+)/',f)
    if m: return m.group(1),"阶段负责人"
    d=f.split('/')[0]
    return {"docs":("P0-P1","架构师/文档负责人"),"adr":("P1 起","架构师"),"prompts":("对应阶段","文档负责人"),"tests":("P1 起","QA"),"templates":("P0","文档负责人"),"evidence":("P0 起","执行者"),"traceability":("每阶段","文档负责人")}.get(d,("每阶段","文档负责人"))
idx="# 文档索引\n## 全部文档\n"
cur=None
for f in files:
    d=os.path.dirname(f) or '根目录'
    if d!=cur: idx+=f"### {d}\n"; cur=d
    idx+=f"- [{os.path.basename(f)}]({os.path.relpath(f,'docs')})\n"
idx+="### 非 Markdown\n"+"".join(f"- [{f}](../{f})\n" for f in sorted(glob.glob('schemas/*')+glob.glob('examples/*.ts')+glob.glob('scripts/**/*.py',recursive=True)))
open('docs/00-DOCUMENT-INDEX.md','w').write(idx)
dt="# 文档追踪\n## 矩阵\n| 文档 | 生成阶段 | 更新责任 | 状态 |\n|---|---|---|---|\n"+"".join(f"| [{f}](../{f}) | {owner(f)[0]} | {owner(f)[1]} | {status(f)} |\n" for f in files)
os.makedirs('traceability',exist_ok=True); open('traceability/DOCUMENT-TRACEABILITY.md','w').write(dt)
for f in files:
    s=open(f).read()
    if '> 文档版本' in s: continue
    first,rest=s.split('\n',1)
    hs=[];infence=False
    for l in rest.split('\n'):
        if l.startswith('```'): infence=not infence
        elif not infence and l.startswith('## '): hs.append(l[3:].strip())
    anchor=lambda h:re.sub(r'[^\w\- ]','',h.lower()).replace(' ','-')
    today=datetime.date.today().isoformat()
    head=f"{first}\n\n> 文档版本 0.3.0 ｜ 状态：{status(f)} ｜ 更新：{today} ｜ [索引]({os.path.relpath('docs/00-DOCUMENT-INDEX.md',os.path.dirname(f) or '.')})\n\n**目录**："+" · ".join(f"[{h}](#{anchor(h)})" for h in hs)+"\n\n"
    # 标题与表格前留空行，保证渲染
    out=[];infence=False
    for l in rest.split('\n'):
        if not infence and out and out[-1]!='' and (l.startswith('#') or (l.startswith('|') and not out[-1].startswith('|')) or l.startswith('```') or (l.startswith('- ') and not out[-1].startswith('- ')) or out[-1].startswith('#')): out.append('')
        if l.startswith('```'): infence=not infence
        out.append(l)
    open(f,'w').write(head+'\n'.join(out))
print(len(files),'md')
