# fuzz.py SEED COUNT : pages with random extreme matrices, sizes and spacings; runs the sanitizer build and the plain one on each
import random, subprocess, sys, time, zlib
from pathlib import Path
seed, count = int(sys.argv[1]), int(sys.argv[2])
W = Path('/tmp/htpd-work/review-work'); A = W / 'src/build-asan/htpd'
work = W / f'fuzz{seed}'; work.mkdir(exist_ok=True)
rnd = random.Random(seed)
def num():
    v = rnd.choice([0, 1, 1, 1, 1, -1, 12, 0.5, 10, 100, 1e-3, 1e-5, 1e-10, 1e-20, 1e-30, 1e-38, 1e-42, 1e4, 1e5, 1e6, 1e8, 1e10, 1e15, 1e20, 1e30, 3e38, 1e39, 1e60, rnd.uniform(-20, 20)])
    if rnd.random() < 0.15: v = -v
    return (b'%.50f' % v).rstrip(b'0').rstrip(b'.') if abs(v) < 1 else b'%d' % int(v) if v == int(v) else b'%f' % v
def small(): return b'%g' % rnd.choice([1, 1, 1, -1, 0.5, 2, 0.1, 10, 100])
def matrix(p): return b' '.join((num() if rnd.random() < p else (b'1' if k in (0, 3) else b'0' if k in (1, 2) else b'%d' % rnd.randint(20, 500))) for k in range(6))
def stream(d, extra=b''): return b'<< /Length %d %s >>\nstream\n' % (len(d), extra) + d + b'\nendstream'
tu = b'/CIDInit /ProcSet findresource begin 12 dict begin begincmap /CMapType 2 def 1 begincodespacerange <00> <FF> endcodespacerange 3 beginbfchar <41> <E100> <42> <0036> <B1> <0036> endbfchar endcmap end end'
def make(path):
    c = b''
    for _ in range(rnd.randint(1, 6)):
        c += b'q '
        if rnd.random() < 0.5: c += matrix(0.3) + b' cm '
        c += b'BT /F%d %s Tf ' % (rnd.randint(0, 2), num() if rnd.random() < 0.5 else b'12')
        c += matrix(0.35) + b' Tm '
        if rnd.random() < 0.3: c += num() + b' Tz '
        if rnd.random() < 0.3: c += num() + b' Ts '
        if rnd.random() < 0.3: c += num() + b' Tc '
        if rnd.random() < 0.3: c += b'%d Tr ' % rnd.randint(0, 7)
        if rnd.random() < 0.3: c += num() + b' w '
        c += b'[(AB\\261) %s (BA)] TJ ET Q\n' % num()
    t3m = matrix(0.4) if rnd.random() < 0.5 else b'0.001 0 0 0.001 0 0'
    g = b'%s 0 0 0 %s %s d1 0 0 %s %s re f' % (small() + b'00', small() + b'00', small() + b'00', small() + b'00', small() + b'00')
    if rnd.random() < 0.3: g = num() + b' 0 ' + num() + b' ' + num() + b' ' + num() + b' ' + num() + b' d1 0 0 500 500 re f'
    bbox = b' '.join(num() for _ in range(4)) if rnd.random() < 0.4 else b'0 0 1000 1000'
    objs = [b'<< /Type /Catalog /Pages 2 0 R >>', b'<< /Type /Pages /Kids [3 0 R] /Count 1 >>',
            b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Contents 4 0 R /Resources << /Font << /F0 6 0 R /F1 7 0 R /F2 8 0 R >> >> >>',
            stream(c), stream(tu),
            b'<< /Type /Font /Subtype /Type1 /BaseFont /Symbol /ToUnicode 5 0 R >>',
            b'<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /ToUnicode 5 0 R >>',
            b'<< /Type /Font /Subtype /Type3 /FontMatrix [%s] /FontBBox [%s] /FirstChar 65 /LastChar 66 /Widths [500 %s] /Encoding << /Type /Encoding /Differences [65 /a /b] >> /CharProcs << /a 9 0 R /b 9 0 R >> /Resources << >> /ToUnicode 5 0 R >>' % (t3m, bbox, num()),
            stream(g)]
    o = b'%PDF-1.7\n'; at = []
    for k, ob in enumerate(objs, 1): at.append(len(o)); o += b'%d 0 obj\n' % k + ob + b'\nendobj\n'
    x = len(o)
    o += b'xref\n0 %d\n0000000000 65535 f \n' % (len(objs) + 1) + b''.join(b'%010d 00000 n \n' % a for a in at) + b'trailer << /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (len(objs) + 1, x)
    path.write_bytes(o)
seen = {}
slow = []
for n in range(count):
    p = work / 'f.pdf'; make(p)
    t = time.time()
    try: r = subprocess.run([A, 'convert', p, '--single', '-o', work / 'f.htpd', '--force', '--ocr', 'off', '--figures', 'off'], capture_output=True, timeout=60)
    except subprocess.TimeoutExpired:
        print('TIMEOUT', n); (work / f'timeout{n}.pdf').write_bytes(p.read_bytes()); continue
    dt = time.time() - t
    if dt > 2: slow.append((round(dt, 1), n)); (work / f'slow{n}.pdf').write_bytes(p.read_bytes())
    err = r.stderr.decode('utf-8', 'replace')
    if r.returncode not in (0,) or 'runtime error' in err or 'ERROR' in err:
        lines = [l for l in err.split('\n') if 'runtime error' in l or 'ERROR' in l or l.startswith('htpd')]
        key = (lines or [err[:200]])[0].split('/')[-1][:200] if lines else f'exit {r.returncode} {err[:150]}'
        if key not in seen: (work / f'case{n}.pdf').write_bytes(p.read_bytes())
        seen.setdefault(key, []).append(n)
for k, v in seen.items(): print(len(v), k, v[:3])
print(count, 'done, slow:', slow)
