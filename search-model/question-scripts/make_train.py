"""TRAIN questions, written by claude-haiku-5-5. Goes through all pieces in a fixed order and can be started again: work/train_raw.jsonl keeps every answer."""
import sys, random, concurrent.futures as cf; from common import *
MODEL='claude-haiku-5-5'; SEED='train-1'
PEOPLE=['a technician on site who is in a hurry','a student from Brazil','a retired engineer','a newcomer on the first day','a manager who must decide something today','a hobbyist in the garage','an angry customer because something does not work','a worker who speaks little English','a teenager','somebody who knows an older version','an auditor who checks the rules','a colleague who must explain it to others','a buyer who compares offers','a volunteer','someone typing on a phone','a journalist','a nurse on the night shift','a farmer','an administrator at three in the morning','a careful grandmother','a teacher who prepares a lesson','a programmer from Poland','an engineer from Japan','a shop owner','a researcher from another field','a driver','a trainee electrician','a lawyer','a tourist','a new member of the team','a tester who looks for mistakes','a parent']
T=(Q/'scripts/prompt_train.txt').read_text(encoding='utf-8')
OWN=['the way normal people ask. They do not know the words of the document and say the thing with OTHER words: "how hot may it get" for "maximum operating temperature", "does not come on any more" for "fails to boot", "throw old copies away" for "purge expired backups". Before you write one, look at the important words of the passage and choose other ones: at most one out of four may be the same. Short ones and full sentences; some in the simple or clumsy English of people with another mother tongue ("why my screen stay black after i plug it?").',
 'the way normal people ask, in plain sentences with capital letters and a question mark. They do not know the special words of the document, so its special terms must not come in: "How hot may the box get?" for "maximum operating temperature", "What if the machine does not come on any more?" for "failure to boot". Words that everybody would use anyway (battery, password, the name of the product) may stand there, but at most one third of the important words may be words of the passage.',
 'the way normal people ask. They describe what they want to do or what went wrong, not the name of the function: "My laptop loses the network when I close the lid, can I stop that?" for "disabling suspend of the interface". At most one third of the important words of the question may stand in the passage. About half are plain sentences with capitals and a question mark, the others are quickly typed, short, or in simple English with small mistakes ("where i find the number of the part?").']
TWO=['Which fuse do I need and where does it sit?','How long does the course take and what must I bring?','Who may sign the form and until when?','What does the red light mean and how do I switch it off?','When was the bridge built and why was it closed?','How often must the filter be changed and what happens if I forget it?']
def prompt(i,ids,seed,D):
    rng=random.Random(f'{seed}/{i}/{ids[0]}'); good=sum(p['n'] for p in (passages_of(i)[j] for j in ids) if not p['junk']); n=max(6,min(13,round(good/270)))
    ne=round(n*.5); nt=1 if n<13 or rng.random()<.6 else 2; nk=1 if n<9 or rng.random()<.4 else 2; nx=n-ne-nt-nk; nu=1 if rng.random()<.55 else 2
    return T.format(title=(D[i]['title'] or 'unknown')[:120].replace('"',"'"),piece=show(i,ids),people='; '.join(rng.sample(PEOPLE,3)),n=n,ne=ne,nx=nx,nk=nk,nt=nt,nu=nu,everyday=rng.choice(OWN),two=rng.choice(TWO))
RAW=W/'train_raw.jsonl'
def jobs():
    D=split(); out=[]; skip={'a-live-manual-live-manual-portrait-en-a4','a-elmer-ElmerModelsManual','a-elmer-ElmerSolverManual','a-elmer-ElmerTutorials'}   # titles only; licence CC-BY-ND, not free
    for i in D['train']:
        if i in skip: continue
        ps=pieces(i,how_many(i,sum(p['n'] for p in passages_of(i) if p['junk']!=1)),SEED); rng=random.Random(f'order/{i}')
        for k,ids in enumerate(ps): out.append(((k+rng.random())/len(ps)*(1.5 if i[0]=='c' else 1),i,k,ids))
    out.sort(key=lambda x:(x[0],x[1])); return out
def main(upto,most):
    D=docs(); done={}
    if RAW.exists():
        for l in open(RAW,encoding='utf-8'):
            d=json.loads(l)
            if not d['err'] or d['err']=='refusal': done[(d['doc'],d['k'])]=1
    todo=[j for j in jobs()[:upto] if (j[1],j[2]) not in done]; print('pieces to do',len(todo),'done before',len(done),flush=True); stop=threading.Event(); n=[0,0]
    def one(j):
        if stop.is_set(): return
        _,i,k,ids=j; pr=prompt(i,ids,SEED,D)
        try: t,c,e=ask(pr,MODEL,'train',reserve=9.0-most)
        except Budget as x: stop.set(); print('stop:',x,flush=True); return
        if re.search(r'usage limit|rate.?limit|429|overloaded|529',e,re.I): time.sleep(20)
        with lock, open(RAW,'a',encoding='utf-8') as g: g.write(json.dumps(dict(doc=i,k=k,ids=ids,text=t,cost=c,err=e),ensure_ascii=False)+'\n')
        n[0]+=1; n[1]+=bool(e)
        if n[0]%50==0: print(n,'spent',round(spent(),3),flush=True)
    with cf.ThreadPoolExecutor(6) as ex: list(ex.map(one,todo))
    print('finished',n,'spent',round(spent(),3),flush=True)
if __name__=='__main__': main(int(sys.argv[1]),float(sys.argv[2]))
