"""Ways of choosing the text from the scores (nbs_NAME.pkl), measured on the natural questions. No network runs here."""
import sys, pickle, collections
from common import norm

D = pickle.load(open(f'nbs_{sys.argv[1]}.pkl', 'rb'))
BUDGETS = (300, 500, 700, 1000, 1500, 2000, 3000)


def grow(doc, order, scores, budget, *, head=9, neighbours=0, gap=None, skip=True):
    """Passages by score; `neighbours` of the best ones come right after them. A header line costs `head`."""
    size, path = doc['size'], doc['path']
    got, n = set(), 0
    best = scores[order[0]] if order else 0
    queue = []
    for k, i in enumerate(order):
        if gap is not None and k and scores[i] < best - gap:
            break
        queue.append(i)
        if k < neighbours:
            queue += [j for j in (i + 1, i - 1) if 0 <= j < len(size) and path[j] == path[i]]
    for i in queue:
        if i in got:
            continue
        joined = (i - 1 in got and path[i - 1] == path[i]) + (i + 1 in got and i + 1 < len(path) and path[i + 1] == path[i])
        cost = size[i] + (head if joined == 0 else 0 if joined == 1 else -head) + (doc['head'][i] if not joined else 0)
        if got and n + cost > budget:
            if skip:
                continue
            break
        got.add(i)
        n += cost
    return got, n


def measure(name, way):
    r = collections.defaultdict(list)
    for doc in D:
        for q in doc['q']:
            if q['an'] is None or not q['c']:
                if q['an'] is not None:
                    for b in BUDGETS:
                        r[doc['name'], b].append(False)
                continue
            for b in BUDGETS:
                got, n = way(doc, q, b)
                e = '\n'.join(doc['n'][i] for i in sorted(got))
                r[doc['name'], b].append(all(a in norm(e) for a in q['an']))
                r[doc['name'], b, 'n'].append(n)
    m = lambda x: sum(x) / max(1, len(x))
    print(f'{name:34}' + ' '.join(f"{b}:{m(r['natural', b]):.3f}({m(r['natural', b, 'n']):.0f})" for b in BUDGETS), '| tuning', ' '.join(f"{m(r['tuning', b]):.2f}" for b in BUDGETS))


def ordered(q, scores=None):
    s = dict(zip(q['c'], scores or q['s']))
    return sorted(q['c'], key=lambda i: -s[i]), s


def smooth(doc, q, a):
    s = dict(zip(q['c'], q['s']))
    low = min(q['s']) if q['s'] else 0
    out = []
    for i in q['c']:
        near = max([s.get(j, low) for j in (i - 1, i + 1) if 0 <= j < len(doc['path']) and doc['path'][j] == doc['path'][i]] or [low])
        out.append(s[i] + a * max(0, near - s[i]))
    return out


for k in (80, 100):
    measure(f'by score, best {k} read', lambda d, q, b: grow(d, *ordered(dict(q, c=q['c'][:k], s=q['s'][:k])), b))
for g in (4, 6, 8):
    measure(f'by score, gap {g}', lambda d, q, b: grow(d, *ordered(q), b, gap=g))
for n in (1, 2, 3, 5, 100):
    measure(f'neighbours of the best {n}', lambda d, q, b: grow(d, *ordered(q), b, neighbours=n))
for a in (0.3, 0.5, 0.7):
    measure(f'smoothed {a}', lambda d, q, b: grow(d, *ordered(q, smooth(d, q, a)), b))
measure('all that was read (the ceiling)', lambda d, q, b: (set(q['c']), 0))
