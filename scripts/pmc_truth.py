"""Ground truth from the publisher's JATS XML: headings, paragraphs in order, tables as grids."""
import re, unicodedata
from lxml import etree
def norm(s):
    s = unicodedata.normalize("NFKC", s).lower()
    s = re.sub(r"[\u2010-\u2015\u2212]", "-", s)
    return s
def words(s): return re.findall(r"[a-z0-9\u00c0-\u024f\u0370-\u03ff]+", norm(s))
def key(s): return "".join(words(s))
def cellkey(s): return re.sub(r"[\s\u200b\u00ad]+", "", norm(s)).replace("\u2009","").replace("*","")
SKIP = {"table-wrap","fig","fig-group","table-wrap-group","boxed-text","supplementary-material","disp-formula","inline-formula","tex-math","disp-formula-group"}
def local(e): return etree.QName(e).localname if isinstance(e.tag, str) else ""
def text_of(e, skip=SKIP):
    out = [e.text or ""]
    for c in e:
        if local(c) not in skip and isinstance(c.tag, str): out.append(text_of(c, skip))
        out.append(c.tail or "")
    return "".join(out)
def flat(s): return re.sub(r"\s+", " ", s).strip()
def grid(table):
    rows = []; spans = {}
    trs = [tr for tr in table.iter() if local(tr) == "tr"]
    for r, tr in enumerate(trs):
        row = []; c = 0
        def fill():
            nonlocal c
            while (r, c) in spans: row.append(""); c += 1
        for td in tr:
            if local(td) not in ("td", "th"): continue
            fill()
            cs = int(td.get("colspan") or 1) if (td.get("colspan") or "1").isdigit() else 1
            rs = int(td.get("rowspan") or 1) if (td.get("rowspan") or "1").isdigit() else 1
            t = flat(text_of(td, skip={"tex-math"}))
            row.append(t); 
            for k in range(1, rs):
                for j in range(cs): spans[(r + k, c + j)] = 1
            c += 1
            for _ in range(cs - 1): row.append(""); c += 1
        fill(); rows.append(row)
    return rows
def truth(path):
    root = etree.parse(path, etree.XMLParser(recover=True, huge_tree=True, resolve_entities=False, no_network=True)).getroot()
    T = {"headings": [], "all_titles": set(), "paras": [], "tables": [], "title": ""}
    t = root.find(".//{*}article-title")
    if t is not None: T["title"] = flat(text_of(t))
    for e in root.iter():
        if local(e) == "title": T["all_titles"].add(key(text_of(e)))
    body = root.find(".//{*}body")
    def walk(e, depth):
        for c in e:
            n = local(c)
            if n == "sec":
                tt = next((x for x in c if local(x) == "title"), None)
                if tt is not None and key(text_of(tt)): T["headings"].append((flat(text_of(tt)), depth))
                walk(c, depth + 1)
            elif n == "p":
                p = flat(text_of(c)); 
                if len(words(p)) >= 12: T["paras"].append(p)
            elif n in ("list", "list-item", "disp-quote", "def-list"): walk(c, depth)
    if body is not None: walk(body, 1)
    for tw in root.iter():
        if local(tw) != "table-wrap": continue
        lab = next((flat(text_of(x)) for x in tw if local(x) == "label"), "")
        for tb in tw.iter():
            if local(tb) == "table":
                g = grid(tb)
                if len(g) >= 2 and max(map(len, g)) >= 2: T["tables"].append({"label": lab, "rows": g})
    return T
