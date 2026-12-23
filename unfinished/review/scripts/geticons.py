import io, json, sys, tarfile, urllib.request
from pathlib import Path
from fontTools.ttLib import TTFont
out = Path(sys.argv[1])
for pkg, ver, want in (('font-awesome', '4.7.0', 'fontawesome-webfont.ttf'), ('@fortawesome%2ffontawesome-free', 'latest', 'fa-solid-900'), ('material-icons', 'latest', 'material-icons.woff'), ('bootstrap-icons', 'latest', 'bootstrap-icons.woff'), ('ionicons', '2.0.1', 'ionicons.ttf'), ('typicons.font', 'latest', 'typicons.ttf')):
    try:
        meta = json.load(urllib.request.urlopen(f'https://registry.npmjs.org/{pkg}/{ver}', timeout=60))
        tar = tarfile.open(fileobj=io.BytesIO(urllib.request.urlopen(meta['dist']['tarball'], timeout=120).read()))
        ms = [m for m in tar.getmembers() if m.isfile() and want in m.name and m.name.endswith(('.ttf', '.woff'))]
        print(pkg, [m.name for m in ms][:3])
        f = TTFont(io.BytesIO(tar.extractfile(ms[0]).read())); f.flavor = None
        name = want.split('.')[0]
        if 'glyf' not in f: print('  no glyf'); continue
        f.save(out / f'{name}.ttf'); print('  ', len(f.getBestCmap()))
    except Exception as e: print(pkg, type(e).__name__, e)
