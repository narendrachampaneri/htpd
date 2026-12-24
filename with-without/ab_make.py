# Questions and right answers are fixed here, before any run.
import json,random,hashlib,datetime
T='/tmp/claude-0/s/757132536798/scratchpad/ab/'
# The 20 questions about the owner's own document are not stored here: the document is under licence.
key={}
q=[json.loads(l) for l in open('/home/user/htpd/eval/questions/riscv-debug.jsonl') if l.strip()]
r=random.Random(20261224); pick=[]
for kind,n in ((1,9),(2,5),(3,3),(4,3)):
    pick+=r.sample([x for x in q if x['kind']==kind],n)
name={1:'text',2:'table',3:'several',4:'none'}
key['manual']=[dict(n=i+1,kind=name[x['kind']],question=x['question'],answer=x['answer'] if x['kind']!=4 else 'Not in the document',pages=', '.join(map(str,x.get('gold_pages') or [])),id=x['id']) for i,x in enumerate(pick)]
json.dump(key,open(T+'key/key.json','w'),indent=1,ensure_ascii=False)
RULES='''Answer the {n} questions below from one document only: {where}. Use nothing from your memory and no other source. If the document does not hold the answer, write: Not in the document.

Write exactly one line for each question, and nothing else:
number | short answer with the exact values, units and names | page(s)

Questions:
{qs}
'''
def rules(d,where,only=None):
    k=[x for x in key[d] if only is None or x['n'] in only]
    s=RULES.format(n=len(k),where=where,qs='\n'.join(f"{x['n']}. {x['question']}" for x in k))
    return s if len(k)>1 else s.replace('the 1 questions','the question').replace('for each question','').replace('Questions:','Question:')
def chat(d,name,text,only=None):
    return f'<document name="{name}">\n{text}\n</document>\n\n'+rules(d,'the document in this message',only)
rd=lambda p: open(p,encoding='utf-8',newline='').read()
P=T+'prompt/'
def w(n,s): open(P+n+'.txt','w',encoding='utf-8',newline='').write(s); print(n,len(s))
man=rd(T+'doc/riscv-debug.app.txt'); ht=rd(T+'doc/riscv-debug.htpd')
w('manual-A',chat('manual','riscv-debug.pdf',man))
w('manual-B',rules('manual','the file riscv-debug.pdf in this folder'))
w('manual-C',rules('manual','the file riscv-debug.htpd in this folder'))
w('manual-D',chat('manual','riscv-debug.htpd',ht))
one=[10]   # one table question for the test "one question in a new chat"
w('one-A',chat('manual','riscv-debug.pdf',man,one)); w('one-B',rules('manual','the file riscv-debug.pdf in this folder',one)); w('one-C',rules('manual','the file riscv-debug.htpd in this folder',one))
print(hashlib.sha256(open(T+'key/key.json','rb').read()).hexdigest()[:16],datetime.datetime.now(datetime.timezone.utc).isoformat(timespec='seconds'))
for x in key['manual']: print(x['n'],x['kind'],x['id'],'|',x['question'],'=>',x['answer'][:160],'| p.',x['pages'])
