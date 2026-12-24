"""BLIND questions, written by claude-sonnet-5-6 with another prompt. Prints counts only, never a question. work/blind_raw.jsonl keeps every answer."""
import sys, random, concurrent.futures as cf; from common import *
MODEL='claude-sonnet-5-6'; SEED='blind-1'; RAW=W/'blind_raw.jsonl'
WHO=['a person who bought the product and has a problem with it','someone who has to use this for the first time tomorrow','a person whose job depends on the right number','a citizen who wants to know their rights or duties','a user from abroad with school English','a careful person who checks things before starting','a colleague who was asked and does not know the answer','a specialist from a neighbouring field','someone who heard about it from a friend','an older person who does not like technical words','a student who prepares for an exam','somebody who must report to the boss in ten minutes']
FLAVOUR=['Write one of them as a complete polite sentence and the other one short and hasty.','Write one of them as a complete sentence and the other one in the simple, slightly faulty English of a foreigner.','Write both as normal sentences; one may describe a situation first.','Write one of them as a problem ("I want to ..., what must I ...?") and the other one as a short plain question.']
KEY='- one of bare search words, 2 to 6 of them, no sentence and no question mark (style "keywords").\n'; DOUBLE='- one that asks two things that belong together in one sentence (style "two-part").\n'
MIX=[(('two','one'),KEY+DOUBLE),(('two','two'),KEY),(('three','two'),'')]; PART=(40,35,25)
T=(Q/'scripts/prompt_blind.txt').read_text(encoding='utf-8')
def prompt(i,ids,seed,D,k=1):
    rng=random.Random(f'{seed}/{i}/{ids[0]}'); (ne,nx),extra=rng.choices(MIX,PART)[0]
    return T.format(title=(D[i]['title'] or 'a document')[:120].replace('"',"'"),piece=show(i,ids),who=rng.choice(WHO),flavour=rng.choice(FLAVOUR),ne=ne,nx=nx,extra=extra,nu='two questions' if k==0 else 'one question')
def jobs():
    out=[]
    for i in split()['blind']:
        ps=pieces(i,3,SEED,size=(1100,1800)); out+=[(k,i,k,ids) for k,ids in enumerate(ps)]
    out.sort(key=lambda x:(x[0],x[1])); f=W/'blind_more.json'          # documents that need more questions: {id: number of further pieces}
    if f.exists():
        for i,m in sorted(json.load(open(f)).items()): out+=[(9,i,10+k,ids) for k,ids in enumerate(pieces(i,max(2,m),SEED+'-more',size=(1100,1800))[:m])]
    return out
if __name__=='__main__' and sys.argv[1]=='try':   # on TRAIN documents only
    D=docs(); rng=random.Random('b-try'); pick=[rng.choice([i for i in split()['train'] if i[0]==k]) for k in ('c',)]
    for i in pick:
        ids=pieces(i,3,'b-try',size=(2000,3000))[0]; t,c,e=ask(prompt(i,ids,'b-try',D,0),MODEL,'try'); ps=passages_of(i); print('=====',i,D[i]['title'][:80],'tokens',sum(ps[j]['n'] for j in ids),'cost',round(c,5),e)
        for d in json_lines(t)[0]: r,why=check(d,ps,set(ids)); print('ok ' if r else 'NO ',d.get('style'),'|',d.get('q'),'|',d.get('p'),'|',d.get('a'),'|',d.get('a2') or '','|',d.get('look') or '','|',(r or {}).get('share',''),why)
