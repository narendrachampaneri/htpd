"""Does the output still hold every word that can be SEEN? Independent judge: MuPDF, which leaves out clipped and off-page letters.
usage: lost_words.py BEFORE AFTER - only documents whose notes say that hidden text was skipped"""
import sys, re, glob, collections, unicodedata, warnings; warnings.filterwarnings("ignore")
import pymupdf
from concurrent.futures import ProcessPoolExecutor
A, B = sys.argv[1:3]
pymupdf.TOOLS.mupdf_display_errors(False)
def words(t): return collections.Counter(re.findall(r"[^\W_]+", unicodedata.normalize("NFKC", t).lower()))
def one(f):
    after = open(f, encoding="utf-8", errors="replace").read()
    if "characters of hidden text" not in after: return None
    d = pymupdf.open(f.replace(B, "a.pdf")); seen = words("\n".join(p.get_text("text", flags=64) for p in d))
    before = open(f.replace(B, A), encoding="utf-8", errors="replace").read(); a, b = words(before), words(after)
    # words that can be seen, are missing now and were there before
    return f, sum(seen.values()), sum((seen - a).values()), sum((seen - b).values()), (seen - b) - (seen - a), sum(a.values()) - sum(b.values())
if __name__ == "__main__":
    fs = sorted(glob.glob(f"data/pmc/*/{B}") + glob.glob(f"data/pmctrain/*/{B}") + glob.glob(f"data/wild/*/{B}"))
    with ProcessPoolExecutor(4) as ex: R = [r for r in ex.map(one, fs) if r]
    print(len(R), "documents;", sum(r[1] for r in R), "words can be seen; missing before", sum(r[2] for r in R), "missing after", sum(r[3] for r in R), "; words taken out", sum(r[5] for r in R))
    for r in sorted(R, key=lambda r: -sum(r[4].values()))[:12]: print("  ", r[0], "newly missing:", dict(r[4].most_common(12)))
