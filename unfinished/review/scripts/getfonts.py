# getfonts.py OUTDIR name[:subset] ... : fetches @fontsource packages, writes the regular face of each as TTF
import io, json, re, sys, tarfile, urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from fontTools.ttLib import TTFont
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
def get(job):
    name, _, subset = job.partition(':')
    subset = subset or 'latin'
    target = out / f'{name}-{subset}.ttf'
    if target.exists(): return f'{job} have'
    try:
        meta = json.load(urllib.request.urlopen(f'https://registry.npmjs.org/@fontsource%2f{name}/latest', timeout=60))
        data = urllib.request.urlopen(meta['dist']['tarball'], timeout=120).read()
        tar = tarfile.open(fileobj=io.BytesIO(data))
        names = [m for m in tar.getmembers() if m.isfile() and re.search(rf'/files/{re.escape(name)}-{subset}-\d+-normal\.woff$', m.name)]
        names.sort(key=lambda m: abs(int(re.search(r'-(\d+)-normal', m.name).group(1)) - 400))
        if not names: return f'{job} no file'
        font = TTFont(io.BytesIO(tar.extractfile(names[0]).read()))
        font.flavor = None
        font.save(target)
        return f'{job} ok {len(font.getBestCmap())}'
    except Exception as e:
        return f'{job} FAILED {type(e).__name__} {e}'
with ThreadPoolExecutor(8) as pool:
    for r in pool.map(get, sys.argv[2:]): print(r)
