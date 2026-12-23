import random, subprocess, sys, time
from pathlib import Path
seed, count, src = int(sys.argv[1]), int(sys.argv[2]), Path(sys.argv[3]).read_bytes()
W = Path('/tmp/htpd-work/review-work'); A = Path('/tmp/htpd-work/src-asan/build/htpd')
work = Path('/tmp/htpd-work') / f'fuzz{seed}'; work.mkdir(exist_ok=True)
rnd = random.Random(seed); seen = {}; slow = []
for n in range(count):
    b = bytearray(src)
    for _ in range(rnd.choice([1, 2, 4, 8, 20])):
        k = rnd.randrange(len(b)); r = rnd.random()
        if r < 0.5: b[k] = rnd.randrange(256)
        elif r < 0.7: b[k] ^= 1 << rnd.randrange(8)
        elif r < 0.85 and chr(b[k]).isdigit(): b[k] = ord(rnd.choice('0123456789'))
        else: j = rnd.randrange(len(b)); m = rnd.randint(1, 30); b[k:k + m] = b[j:j + m]
    p = work / 'f.pdf'; p.write_bytes(bytes(b)); t = time.time()
    try: r = subprocess.run([A, 'convert', p, '--single', '-o', work / 'f.htpd', '--force', '--ocr', 'off', '--figures', 'off'], capture_output=True, timeout=60)
    except subprocess.TimeoutExpired: print('TIMEOUT', n); (work / f'timeout{n}.pdf').write_bytes(bytes(b)); continue
    if time.time() - t > 2: slow.append(n)
    err = r.stderr.decode('utf-8', 'replace')
    if r.returncode not in (0, 1) or 'runtime error' in err or 'ERROR' in err:
        lines = [l for l in err.split('\n') if 'runtime error' in l or 'ERROR' in l]
        key = lines[0].split('/')[-1][:160] if lines else f'exit {r.returncode} {err[:150]}'
        if key not in seen: (work / f'case{n}.pdf').write_bytes(bytes(b))
        seen.setdefault(key, []).append(n)
for k, v in seen.items(): print(len(v), k, v[:3])
print(count, 'done, slow', slow)
