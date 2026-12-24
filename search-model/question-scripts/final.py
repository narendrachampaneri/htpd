"""The last decision about a question: what the program check and the second reader say together -> the line of qa/train.jsonl or qa/blind.jsonl."""
from common import *
def decide(d,x,ps):
    """d: checked question, x: {'full':[...],'part':[...]} of the second reader or None. Returns (record, '') or (None, reason)."""
    if x is None: return None,'the second reader gave no line for it'
    fl=x['full']; pt=x['part']; fs=set(fl); p=set(d['p'])
    if not d['answerable']:
        if fl: return None,'no-answer question that the document does answer'
        if pt: return None,'no-answer question that the document answers in part'
        return dict(doc=d['doc'],q=d['q'],style=d['style'],sec=[],p=[],a='',answerable=False,near=list(dict.fromkeys(d.get('near') or []))),''
    if d['style']=='two-part' or d.get('a2'):
        if not (p&fs or p<=fs|set(pt)): return None,'the named passages do not answer it, says the second reader'
        n=d['p']+[i for i in fl if i not in p]
    else:
        hold=[i for i in d['p'] if place(d['a'],full(ps[i]))]
        if not set(hold)&fs: return None,'the named passages do not answer it'+(' in full' if set(hold)&set(pt) else '')+', says the second reader'
        n=[i for i in hold if i in fs]+[i for i in d['p'] if i in fs and i not in hold]; n+=[i for i in fl if i not in n]
    if len(n)>4: return None,'more than four passages answer it'
    r=dict(doc=d['doc'],q=d['q'],style=d['style'],sec=list(dict.fromkeys(ps[i]['sec'] for i in n)),p=n,a=d['a'],answerable=True)
    if d.get('a2'): r['a2']=d['a2']
    return r,''
