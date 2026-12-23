import re, sys
from pathlib import Path
W = Path("/tmp/htpd-work/wt/reader")
sys.path[:0] = [str(W / "reader"), str(W)]
from htpd_reader import open_bundle
WORD = re.compile(r"[a-z0-9_]+")
def runs(p, n=8):
    out = set()
    for s in open_bundle(p).sections:
        w = WORD.findall((s.title + " " + s.text).lower()); out.update(tuple(w[i:i+n]) for i in range(len(w)-n+1))
    return out
cand, held = open_bundle(Path(sys.argv[1])), runs(Path(sys.argv[2]))
tot = {}
for s in cand.sections:
    w = WORD.findall((s.title + " " + s.text).lower()); i = 0
    while i <= len(w) - 8:
        if tuple(w[i:i+8]) in held:
            j = i
            while j <= len(w) - 8 and tuple(w[j:j+8]) in held: j += 1
            tot.setdefault(" ".join(w[i:j+7]), []).append(s.title[:40]); i = j + 7
        else: i += 1
for k, v in sorted(tot.items(), key=lambda x: -len(x[0].split()))[:int(sys.argv[3])]:
    print(len(k.split()), "words", v[0], "|", k[:230])
print("passages", len(tot))
