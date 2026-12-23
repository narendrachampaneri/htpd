"""Random sample of PMC open-access articles (PDF + publisher XML). Seeded; no picking by hand."""
import sys, re, json, random, urllib.request, urllib.parse, concurrent.futures as cf
from pathlib import Path
out = Path(sys.argv[1]); want = int(sys.argv[2]); seed = int(sys.argv[3])
B = "https://pmc-oa-opendata.s3.amazonaws.com/"
def get(url, t=60):
    with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "corpus-sampler"}), timeout=t) as r: return r.read()
rng = random.Random(seed)
ids = [f"PMC{rng.randint(6000000, 11900000)}" for _ in range(want * 3)]
def one(start):
    try:
        x = get(B + "?list-type=2&max-keys=60&start-after=" + urllib.parse.quote(start)).decode()
        keys = re.findall(r"<Key>([^<]*)</Key>", x)
        for art in dict.fromkeys(k.split("/")[0] for k in keys):
            f = f"{art}/{art}"
            if f"{f}.pdf" in keys and f"{f}.xml" in keys and f"{f}.json" in keys:
                meta = get(B + f"{f}.json").decode()
                pdf = get(B + f"{f}.pdf"); xml = get(B + f"{f}.xml")
                if not pdf.startswith(b"%PDF") or len(pdf) > 12_000_000: return None
                d = out / art; d.mkdir(exist_ok=True)
                (d / "a.pdf").write_bytes(pdf); (d / "a.xml").write_bytes(xml); (d / "a.json").write_text(meta)
                return art
    except Exception as e:
        return None
got = []
with cf.ThreadPoolExecutor(10) as ex:
    for r in ex.map(one, ids):
        if r and r not in got: got.append(r)
        if len(got) >= want: 
            for f in []: pass
            break
    ex.shutdown(wait=False, cancel_futures=True)
print(len(got), "articles"); 
