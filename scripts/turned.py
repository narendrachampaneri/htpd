import glob, warnings; warnings.filterwarnings("ignore")
import pymupdf
from concurrent.futures import ProcessPoolExecutor
pymupdf.TOOLS.mupdf_display_errors(False)
def one(f):
    d = pymupdf.open(f); t = [p.number + 1 for p in d if p.rotation in (90, 270)]
    return f, t, sum(bool(d[i - 1].get_images() or len(d[i - 1].get_drawings()) > 9) for i in t)
if __name__ == "__main__":
    fs = sorted(glob.glob("data/pmc/*/a.pdf") + glob.glob("data/pmctrain/*/a.pdf") + glob.glob("data/wild/*/a.pdf"))
    with ProcessPoolExecutor(4) as ex: R = [r for r in ex.map(one, fs) if r[1]]
    print(len(R), "documents with turned pages,", sum(len(r[1]) for r in R), "pages,", sum(r[2] for r in R), "of them with pictures or drawings")
    open("turned.txt", "w").write("\n".join(r[0] for r in R if r[2]))
