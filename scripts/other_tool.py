"""Run the comparison tool on one PDF (OCR off so both tools read the text layer only). usage: other_tool.py mode pdf out"""
import sys, time, os
mode, pdf, out = sys.argv[1:4]
os.environ.setdefault("OMP_NUM_THREADS", "1")
t = time.time()
if mode == "layout":
    import pymupdf.layout, pymupdf4llm
else:
    import pymupdf4llm
    try: pymupdf4llm.use_layout(False)
    except Exception: pass
try: md = pymupdf4llm.to_markdown(pdf, use_ocr=False) if mode == "layout" else pymupdf4llm.to_markdown(pdf)
except TypeError: md = pymupdf4llm.to_markdown(pdf)
open(out, "w", encoding="utf-8").write(md); print(f"{time.time()-t:.2f} {pdf}")
