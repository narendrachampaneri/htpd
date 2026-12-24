import unicodedata
class Tok:
    """WordPiece as BERT does it: small letters, no accents, signs stand alone, the longest known piece first."""
    def __init__(s, folder): s.v={w.rstrip("\n"):i for i,w in enumerate(open(folder+'/vocab.txt',encoding='utf-8'))}; s.c={}
    def words(s,t):
        out=[]; cur=''
        for ch in unicodedata.normalize('NFD',t.lower()):
            k=unicodedata.category(ch)
            if k=='Mn' or ch in '\x00\ufffd' : continue
            if ch.isspace() or k in('Cc','Cf'):
                if cur: out.append(cur); cur=''
            elif k[0]=='P' or ch in '$+<=>^`|~' or '\u4e00'<=ch<='\u9fff':
                if cur: out.append(cur); cur=''
                out.append(ch)
            else: cur+=ch
        if cur: out.append(cur)
        return out
    def piece(s,w):
        r=s.c.get(w)
        if r is None:
            r=[]; a=0
            while a<len(w):
                b=len(w)
                while b>a and (('##' if a else '')+w[a:b]) not in s.v: b-=1
                if b==a or len(w)>100: r=[100]; break
                r.append(s.v[('##' if a else '')+w[a:b]]); a=b
            s.c[w]=r
        return r
    def ids(s,t): return [i for w in s.words(t) for i in s.piece(w)]
