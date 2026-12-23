"""How much text of a PDF can nobody see, because it lies outside the page or is cut away (clipped)?"""
import sys, warnings; warnings.filterwarnings("ignore")
import pymupdf as fitz, glob, collections
from concurrent.futures import ProcessPoolExecutor
fitz.TOOLS.mupdf_display_errors(False); fitz.TOOLS.mupdf_display_warnings(False)
def count(page, flags):
    return sum(1 for b in page.get_text("rawdict", flags=flags)["blocks"] if b["type"] == 0 for l in b["lines"] for s in l["spans"] for c in s["chars"] if not c["c"].isspace())
def one(f):
    try:
        d = fitz.open(f); a = m = c = 0; pages = 0
        for p in d:
            x = count(p, 0); y = count(p, fitz.TEXT_MEDIABOX_CLIP); z = count(p, fitz.TEXT_MEDIABOX_CLIP | fitz.TEXT_CLIP)
            a += x; m += x - y; c += y - z; pages += x - z > 20
        return f, len(d), a, m, c, pages
    except Exception as e: return f, 0, 0, 0, 0, 0
if __name__ == "__main__":
    print({k: getattr(fitz, k) for k in dir(fitz) if "CLIP" in k})
    S = {"articles": glob.glob("data/pmc/*/a.pdf") + glob.glob("data/pmctrain/*/a.pdf"), "web PDFs": glob.glob("data/wild/*/a.pdf"),
         "benchmark": glob.glob("/home/user/htpd/eval/docs/*.pdf") + glob.glob("/home/user/htpd/tests/data/*.pdf") + glob.glob("/home/user/htpd/build/zoo/*.pdf") + glob.glob("/home/user/htpd/build/bench/**/*.pdf", recursive=True)}
    with ProcessPoolExecutor(4) as ex:
        for name, fs in S.items():
            R = [r for r in ex.map(one, sorted(fs)) if r[2]]
            H = [r for r in R if r[3] + r[4] > 50]
            print(f"{name}: {len(R)} PDFs with text; {len(H)} hold more than 50 hidden characters ({len(H)/max(1,len(R)):.1%})")
            for r in sorted(H, key=lambda r: -(r[3] + r[4]) / r[2])[:14]: print(f"    {r[0].split('/')[-2]}/{r[0].split('/')[-1]}: {r[1]} pages, {r[2]} characters, {r[3]} outside the page + {r[4]} cut away = {(r[3]+r[4])/r[2]:.1%}, on {r[5]} pages")
