"""classify.py NAME IDLIST DIR : where the text of every lost cell went.
 merged   : inside a longer cell of the row that was matched (a column gap was not found)
 merged2  : inside a longer cell of another table row of the same page
 other    : exactly a cell of another table row of the page (the row was cut into several)
 split    : its text stands in pieces in table rows (a wrapped cell was not joined)
 text     : in a paragraph (no table row at all)
 gone     : not on the page in this form (sign, code, other page)"""
import sys, json, collections
from score import T0, truth_of, rb, ar
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
def one(job):
    name, i, root = job; d = Path(root) / i; f = T0 / "out" / name / (i + ".htpd")
    if not f.exists() or json.loads((d / "a.json").read_text()).get("is_historical_ocr"): return []
    T = truth_of(d)
    if not T["paragraphs"]: return []
    h = rb.parse_htpd(f)
    lines = [(p, line, b) for b, block in enumerate(h.table_blocks) for p, line in block]
    cells_of = [list(filter(None, map(ar.cell_key, ar.split_row(line)))) for _p, line, _b in lines]
    rows = [collections.Counter(c) for c in cells_of]
    rows_with = collections.defaultdict(set)
    for r, row in enumerate(rows):
        for cell in row: rows_with[cell].add(r)
    para = collections.defaultdict(str)
    for kind, ls in h.units:
        for p, line in ls: para[p] += ar.cell_key(line)
    tab_text = collections.defaultdict(str)
    for (p, _l, _b), cs in zip(lines, cells_of): tab_text[p] += "|" + "|".join(cs)
    used = set(); out = []
    for k, table in enumerate(T["tables"]):
        cells = found = 0; matched = []; pages = collections.Counter()
        for row in table:
            wanted = collections.Counter(filter(None, map(ar.cell_key, row)))
            if wanted.total() < 2: continue
            cells += wanted.total()
            shared = {r: (wanted & rows[r]).total() for cell in wanted for r in rows_with.get(cell, ()) if r not in used}
            best = None
            if shared:
                best = max(shared, key=lambda r: (shared[r], -r)); used.add(best); found += shared[best]
                pages[lines[best][0]] += shared[best]
            matched.append((wanted, best))
        if not cells: continue
        # the pages of the table: where most of its longer cells stand
        for w, _b in matched:
            for c in w:
                if len(c) >= 6:
                    for p, t in para.items():
                        if c in t: pages[p] += 1
        top = [p for p, n in pages.most_common(3) if n >= 0.25 * pages.most_common(1)[0][1]] if pages else []
        cause = collections.Counter()
        for w, b in matched:
            lost = w - (rows[b] if b is not None else collections.Counter())
            for c, n in lost.items():
                if b is not None and any(c in x and c != x for x in cells_of[b]): cause["merged"] += n; continue
                r = [q for q in range(len(lines)) if lines[q][0] in top]
                if any(c == x for q in r for x in cells_of[q]): cause["other"] += n
                elif any(c in x for q in r for x in cells_of[q]): cause["merged2"] += n
                elif len(c) >= 4 and any(c in para[p] for p in top): cause["text"] += n
                elif len(c) >= 4 and sum(1 for q in r for x in cells_of[q] if len(x) >= 3 and x in c) >= 2: cause["split"] += n
                elif any(c in para[p] for p in top): cause["text"] += n
                else: cause["gone"] += n
        out.append(dict(id=i, table=k, cells=cells, found=found, cause=dict(cause), pages=top, rows=len(matched)))
    return out
if __name__ == "__main__":
    name, lst, root = sys.argv[1:4]
    with ProcessPoolExecutor(2) as ex: R = [t for r in ex.map(one, [(name, i, root) for i in open(lst).read().split()], chunksize=4) for t in r]
    json.dump(R, open(T0 / "out" / (name + ".cause.json"), "w"))
    tot = collections.Counter(); main = collections.Counter(); mc = collections.Counter()
    for t in R:
        tot.update(t["cause"])
        if t["found"] < .9 * t["cells"] and t["cause"]:
            m = max(t["cause"], key=t["cause"].get); main[m] += 1; mc[m] += t["cells"] - t["found"]
    print("lost cells by place:", dict(tot.most_common())); print("failing tables by their main place:", dict(main.most_common())); print("cells lost in them:", dict(mc.most_common()))
