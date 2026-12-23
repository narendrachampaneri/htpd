"""For each word that MuPDF sees and the new output lacks: where is it on the page, and what stands there in the output? usage: lost_where.py DOC WORD..."""
import sys, re, unicodedata, subprocess, warnings; warnings.filterwarnings("ignore")
import pymupdf
doc, words = sys.argv[1], sys.argv[2:]
subprocess.run(["/home/user/htpd/build/htpd", "convert", f"data/{doc}/a.pdf", "--single", "-o", "kb1.htpd", "--force", "--ocr", "off", "--figures", "off", "--keep-headers", "-q"], check=True)
out = unicodedata.normalize("NFKC", open("kb1.htpd", encoding="utf-8").read())
flat = re.sub(r"\s+", " ", out).lower()
d = pymupdf.open(f"data/{doc}/a.pdf")
for w in words:
    print(f"== {w}")
    for pno, p in enumerate(d):
        for b in p.get_text("dict", flags=64)["blocks"]:
            for l in b.get("lines", []):
                t = unicodedata.normalize("NFKC", "".join(s["text"] for s in l["spans"]))
                if not re.search(r"(?<![^\W_])" + re.escape(w) + r"(?![^\W_])", t.lower()): continue
                m = re.search(r"(?<![^\W_])" + re.escape(w) + r"(?![^\W_])", t.lower()); ctx = t[max(0, m.start() - 25):m.end() + 25]
                key = re.sub(r"\s+", " ", t[max(0, m.start() - 12):m.end() + 8]).lower()
                if key not in flat: print(f"   p{pno + 1} y={l['bbox'][1]:.0f} x={l['bbox'][0]:.0f} page {p.rect.width:.0f}x{p.rect.height:.0f}: [{ctx}]")
