"""More free articles (CC BY / CC0, no historical scans) for learning. pmc_more.py OUT WANT SEED. Articles we already have are skipped."""
import sys, re, json, random, urllib.request, urllib.parse, concurrent.futures as cf, threading
from pathlib import Path
out = Path(sys.argv[1]); want = int(sys.argv[2]); seed = int(sys.argv[3]); out.mkdir(exist_ok=True)
S = Path('/tmp/htpd-work/data'); have = {p.name for d in ('pmc', 'pmctrain') for p in (S / d).iterdir()} | {p.name for p in out.iterdir()}
base = {h.split('.')[0] for h in have}; lock = threading.Lock(); got = []
B = "https://pmc-oa-opendata.s3.amazonaws.com/"
def get(url, t=60):
    with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "corpus-sampler"}), timeout=t) as r: return r.read()
rng = random.Random(seed); ids = [f"PMC{rng.randint(6000000, 11900000)}" for _ in range(want * 6)]
def one(start):
    if len(got) >= want: return
    try:
        keys = re.findall(r"<Key>([^<]*)</Key>", get(B + "?list-type=2&max-keys=60&start-after=" + urllib.parse.quote(start)).decode())
        for art in dict.fromkeys(k.split("/")[0] for k in keys):
            f = f"{art}/{art}"
            if f"{f}.pdf" in keys and f"{f}.xml" in keys and f"{f}.json" in keys:
                with lock:
                    if art.split('.')[0] in base: return
                    base.add(art.split('.')[0])
                meta = json.loads(get(B + f"{f}.json"))
                if meta.get('license_code') not in ('CC BY', 'CC0') or meta.get('is_historical_ocr'): return
                pdf = get(B + f"{f}.pdf"); xml = get(B + f"{f}.xml")
                if not pdf.startswith(b"%PDF") or len(pdf) > 12_000_000: return
                d = out / art; d.mkdir(exist_ok=True); (d / "a.xml").write_bytes(xml); (d / "a.json").write_text(json.dumps(meta)); (d / "a.pdf").write_bytes(pdf); got.append(art); return
    except Exception: return
with cf.ThreadPoolExecutor(24) as ex: list(ex.map(one, ids))
print(len(got), "articles")
