"""Writes qa/README.md; every number is counted from the files."""
import sys, hashlib; from common import *; import judge as J
ERR=collections.Counter('refused by the model' if "can't help" in json.loads(l)['err'] or json.loads(l)['err']=='refusal' else 'usage limit' if '429' in json.loads(l)['err'] else 'other' for l in open(LEDGER,encoding='utf-8') if json.loads(l)['err'])
S=split(); D=docs(); _n=collections.Counter(json.loads(l)['key'].split('/')[0] for l in open(W/'train_done.jsonl',encoding='utf-8')); PIECES='pieces per document '+', '.join(f'{k}: {v} documents' for k,v in sorted(collections.Counter(_n.values()).items()))
T=[json.loads(l) for l in open(Q/'train.jsonl',encoding='utf-8')]; B=[json.loads(l) for l in open(Q/'blind.jsonl',encoding='utf-8')] if (Q/'blind.jsonl').exists() else []
kind={'a':'A manuals','w':'B real-life PDFs','c':'C articles and training manuals'}; C=collections.Counter
def table(rows,part):
    out=['| source | documents | answerable | everyday | expert | keywords | two-part | not answerable |','|---|---|---|---|---|---|---|---|']
    for k in list('awc')+['all']:
        r=[x for x in rows if k=='all' or x['doc'][0]==k]
        if not r: continue
        a=[x for x in r if x['answerable']]; s=C(x['style'] for x in a); out.append(f"| {kind.get(k,'all')} | {len({x['doc'] for x in r})} | {len(a)} | "+' | '.join(f"{s[z]} ({100*s[z]/max(1,len(a)):.0f} %)" for z in STYLES)+f" | {len(r)-len(a)} |")
    return '\n'.join(out)
cost=C(); calls=C(); tin=C(); tout=C()
for l in open(LEDGER,encoding='utf-8'): d=json.loads(l); k=(d['what'],d['model']); cost[k]+=d['cost']; calls[k]+=1; tin[k]+=d['inp']; tout[k]+=d['out']
def thrown(part):
    f=W/f'{part}_done.jsonl'
    if not f.exists(): return 'nothing yet'
    why=C(); n=kept=0
    for l in open(f,encoding='utf-8'): d=json.loads(l); why.update(d['why']); n+=1; kept+=d['kept']
    al=why.pop('lines',0); return '\n'.join([f'{n} pieces, {al} questions came back, {kept} are kept, {al-kept} thrown away:','']+[f'* {v} {k}' for k,v in why.most_common() if v])
drop=C((i[0],r) for i,r in S['dropped'].items()); sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
t=f'''# Questions in people's own words, with the passages that answer them

Made for the small network that finds the right passage. {sum(x['answerable'] for x in T)} answerable and {sum(not x['answerable'] for x in T)} not answerable questions for training, {sum(x['answerable'] for x in B)} and {sum(not x['answerable'] for x in B)} for the blind test.

**Nobody may read the BLIND documents or their questions** (`blind.jsonl`, the ids under `blind` in `split.json`). They were only counted. The prompts were tried on TRAIN documents only.

**The documents of source B and their questions stay on this machine** (ids `w-...`, licence unknown). The list of manuals (`manuals.tsv`) and the questions of source A (ids `a-...`) may be published. Source C: open-access articles of PubMed Central and the training manuals of the project.

## Files

| file | what |
|---|---|
| `docs/<id>.htpd` | the documents, `htpd convert X.pdf --single --figures off --ocr off` |
| `split.json` | `train`, `blind`, the seed, what was dropped and why, near copies |
| `train.jsonl`, `blind.jsonl` | one question per line: `doc`, `q`, `style`, `sec` (section ids), `p` (passage numbers), `a` (the exact words that hold the answer), `answerable`. A two-part question may have `a2`, the words for its second part. A question that is not answerable has `near`: passages that look close |
| `docs.tsv` | every document of the split: pages, words, passages, questions, web host (B), SHA-256 of the `.htpd` file |
| `manuals.tsv` | source A: package or URL, file, SHA-256, licence as far as the copyright file of the package says it |
| `scripts/` | everything that made this |
| `work/` | raw answers of the models, checked questions, what the second reader said, `costs.jsonl` |

A passage number is `i` of `passages(open_bundle(path))` in `nn/passages.py` (SHA-256 `{sha('/tmp/claude-0/s/757132536798/scratchpad/nn/passages.py')[:16]}...`). The first passage in `p` holds the words of `a`; the others were found to answer the question as well.

## Counts

TRAIN

{table(T,'train')}

BLIND

{table(B,'blind') if B else 'not made yet'}

Documents of the split: TRAIN {dict(C(kind[i[0]] for i in S['train']))}, BLIND {dict(C(kind[i[0]] for i in S['blind']))}. In train.jsonl: {len({x['doc'] for x in T})} documents. Passages per answerable question: TRAIN {dict(sorted(C(len(x['p']) for x in T if x['answerable']).items()))}, BLIND {dict(sorted(C(len(x['p']) for x in B if x['answerable']).items()))}.

## How the documents were chosen

* **A**: {len(open(Q/'dl/a.jsonl').readlines())} PDFs out of Ubuntu packages (xenial to questing, `scripts/manuals_want.txt`, `manuals_more.txt`) and the Apache HTTP Server manual; at most 3 of one project; 6 to 1500 pages; at least 1500 words.
* **B**: CC-MAIN-2021-31-PDF-UNTRUNCATED. From the tables of the corpus (8.3 million PDFs) those with English text, 6 to 300 pages, at least 1800 words and 90 words per page, no form fields, not made by a scanner or an OCR program (776,039 PDFs); shuffled with a fixed seed; taken in this order, at most 2 per web site; after the conversion those with fewer than 1500 words, too few English words or many blanks to fill in were left out; the first 220 stay.
* **C**: the 100 articles of `build/articles/dev` and the 12 training manuals; those with fewer than 1500 words were left out.
* Dropped: {', '.join(f"{kind[k]}: {r} {n}" for (k,r),n in drop.most_common())}.
* Not used for questions although in TRAIN: the Debian live manual (its text layer holds the titles only) and three Elmer manuals (licence CC-BY-ND: not free).

The split was drawn before any question was written (seed `{S['seed']}`): whole projects of A until 24 manuals, 16 of the 220 real-life PDFs. Near copies of a BLIND document were then taken out of TRAIN: titles compared, and 8-word sequences (2 % of the shorter document, or 60 sequences and 0.5 %), without sequences that stand in four or more documents (licence texts).

## How the questions were made

1. A piece of a document (TRAIN 3000 to 5000 tokens, less in short documents; 2 to 11 pieces were laid out for each document by its length, spread over it; every document got one, then the others followed in a mixed order until 7000 questions were reached: {PIECES}; BLIND 1100 to 1800 tokens, 3 pieces per document) goes to the writer: `claude-haiku-5-5` with `scripts/prompt_train.txt` for about 12 answerable questions and 1 or 2 without an answer (three wordings of the everyday rule, 32 kinds of people, 6 examples of double questions: `scripts/make_train.py`), `claude-sonnet-5-6` with `scripts/prompt_blind.txt` for 5 answerable questions and 1 or 2 without an answer (another text, `scripts/make_blind.py`; five and not four for each piece, so that fewer runs were needed). Lists of contents, references, indexes and licences are left out of the pieces.
2. A program checks every question (`check` in `scripts/common.py`): valid JSON; passages that were in the piece; the answer words stand in a named passage (`norm()` of `eval/questions.py`); 3 words or more (key words 2 to 9 and no sentence); no "this section", "the passage"; no 7 words in a row out of the passage; an everyday question has at most 50 % of its content words (stems) in its passages; no duplicates.
3. A second reader (`claude-haiku-5-5`, `scripts/judge.py`) gets the questions of a piece together with passages of the **whole** document: the named ones and the best hits of a word search for the question and for its answer. It does not know which were named. It says which passages answer which question. Questions whose own passage it does not accept are thrown away; other passages that answer as well are added to `p`; more than four: thrown away. A question without an answer is thrown away when some passage answers it, also only in part.

## How hard they are

Place of the first right passage in a word search over the whole document (BM25 as in `nn/exp1.py`, `scripts/rank.py`), TRAIN questions and the 374 natural questions of the project (330 of them, where the answer words stand in one passage of the right section). Not run on BLIND.

```
{(W/'rank.txt').read_text(encoding='utf-8').rstrip()}
```

The everyday questions are the ones that come near to the natural questions; expert questions and key words are much easier for a word search. Give the everyday questions more weight in training, or choose by the place in the word search.

## Thrown away

TRAIN: {thrown('train')}

BLIND: {thrown('blind')}

Runs that gave nothing: {dict(ERR)}. A piece that the model refused was left out.

## Costs

| what | model | runs | tokens in | tokens out | US dollars |
|---|---|---|---|---|---|
'''+'\n'.join(f"| {k[0]} | {k[1]} | {calls[k]} | {tin[k]:,} | {tout[k]:,} | {cost[k]:.3f} |" for k in sorted(cost))+f'''
| all | | {sum(calls.values())} | {sum(tin.values()):,} | {sum(tout.values()):,} | **{sum(cost.values()):.3f}** |

## How to repeat it

```sh
cd qa/scripts                                       # paths are written into the scripts
python3 fetch_manuals.py manuals_want.txt; python3 fetch_manuals.py manuals_more.txt   # A (needs the Contents and Packages files in dl/ubuntu)
python3 -I pick_wild.py; python3 -I fetch_wild.py 330                                  # B (needs the three tables of the corpus in dl/ccmeta)
python3 -I convert.py < ../work/a.tsv               # the same for a2.tsv, w.tsv, c.tsv: id <tab> PDF
PYTHONHASHSEED=0 python3 -I split.py; python3 cut.py
python3 all.py 8.9 7000                             # writer, checks and second reader for BLIND and TRAIN; can be started again, waits at a usage limit, stops before the budget
python3 -I licences.py; python3 readme.py
```

The documents, the split, the pieces and the prompts come out the same (fixed seeds); the answers of the models do not.

## The prompts

Writer for TRAIN (`scripts/prompt_train.txt`; the three everyday rules stand in `scripts/make_train.py`):

~~~
{(Q/'scripts/prompt_train.txt').read_text(encoding='utf-8').rstrip()}
~~~

Writer for BLIND (`scripts/prompt_blind.txt`):

~~~
{(Q/'scripts/prompt_blind.txt').read_text(encoding='utf-8').rstrip()}
~~~

Second reader (`scripts/judge.py`):

~~~
{J.P}
~~~
'''
(Q/'README.md').write_text(t,encoding='utf-8'); print('README.md',len(t))
