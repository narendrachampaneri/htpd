import sys,math,collections
sys.path.insert(0,'/home/user/htpd/reader'); sys.path.insert(0,'/home/user/htpd')
from htpd_reader.tokens import plain_words, STOPWORDS
from htpd_reader.retriever import stem
from eval.questions import norm
def toks(t): return [stem(w) for w in plain_words(t) if w not in STOPWORDS]
class BM:
    def __init__(s, docs, k=1.2, b=0.6):
        s.tf=[collections.Counter(d) for d in docs]; s.n=[len(d) for d in docs]; s.a=sum(s.n)/max(1,len(docs)); s.k,s.b=k,b; df=collections.Counter(w for d in s.tf for w in d); N=len(docs); s.idf={w:math.log(1+(N-c+.5)/(c+.5)) for w,c in df.items()}; s.post=collections.defaultdict(list)
        for i,d in enumerate(s.tf):
            for w in d: s.post[w].append(i)
    def rank(s,q):
        sc=collections.defaultdict(float)
        for w in set(q):
            for i in s.post.get(w,()): f=s.tf[i][w]; sc[i]+=s.idf[w]*f*(s.k+1)/(f+s.k*(1-s.b+s.b*s.n[i]/s.a))
        return sorted(sc.items(),key=lambda x:-x[1])
def gold(q,ps,texts):
    a=q['answer'] if isinstance(q['answer'],list) else [q['answer']]; g=[]
    for x in a:
        x=norm(x); h={i for i,p in enumerate(ps) if p['sec'] in q['gold_sections'] and (x in texts[i] or (len(texts[i])>25 and texts[i] in x))}; g.append(h)
    return g
