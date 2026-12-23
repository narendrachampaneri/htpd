"""One common shape for every tool's output: a list of ("h",level,text) | ("p",text) | ("t",[rows of cells])."""
import re, sys, html
sys.path.insert(0, "/home/user/htpd/reader")
def from_htpd(path):
    from htpd_reader import open_bundle
    b = open_bundle(path); out = []
    for s in b.sections:
        # titles the converter makes up itself are labels, not claims about the document
        if s.heading_from not in ("none", "pages") and s.title != "Front matter" and not re.search(r" - pages? \d+(-\d+)?$", s.title) and not re.fullmatch(r"Page \d+", s.title): out.append(("h", s.level or 1, s.title, s.page_start))
        for k in s.blocks:
            if k.kind == "table": out.append(("t", [[c.strip() for c in r] for r in k.rows()], k.page))
            elif k.kind == "figure": continue
            else: out.append(("p", k.text, k.page))
    return out
def strip_md(s):
    s = re.sub(r"<br\s*/?>", " ", s); s = re.sub(r"</?[a-z]+[^>]*>", "", s)
    s = re.sub(r"!\[[^\]]*\]\([^)]*\)", "", s); s = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", s)
    s = re.sub(r"(\*\*|__|~~|`)", "", s); s = re.sub(r"(?<![A-Za-z0-9])[_*](?=\S)|(?<=\S)[_*](?![A-Za-z0-9])", "", s)
    return html.unescape(re.sub(r"\\([\\`*_{}\[\]()#+\-.!|])", r"\1", s)).strip()
def from_md(text):
    out = []; para = []; tab = []
    def fp():
        if para: out.append(("p", strip_md(" ".join(para)), None)); para.clear()
    def ft():
        if tab: out.append(("t", list(tab), None)); tab.clear()
    for ln in text.split("\n"):
        s = ln.strip()
        if s.startswith("|") and s.endswith("|") and len(s) > 2:
            fp(); cells = [strip_md(c) for c in re.split(r"(?<!\\)\|", s[1:-1])]
            if all(re.fullmatch(r":?-{2,}:?|", c) for c in cells): continue
            tab.append(cells); continue
        ft()
        m = re.match(r"(#{1,6})\s+(.*)", s)
        if m: fp(); out.append(("h", len(m.group(1)), strip_md(m.group(2)), None))
        elif not s: fp()
        else: para.append(s)
    fp(); ft(); return out
