#!/usr/bin/env python3
# Gabungkan template + engine WASM (SINGLE_FILE) + pack KECIL jadi SATU berkas: dist/singularity.html
# Pack besar (> EMBED_MAX byte, default 2 MB) TIDAK ditanam (base64 menggembungkan 33% dan memboroskan RAM):
# disalin apa adanya ke dist/*.sgp, lalu diimpor lewat tombol "Data" dan disimpan di IndexedDB.
import base64, glob, json, os, shutil
r = os.path.dirname(os.path.abspath(__file__))
EMBED_MAX = int(os.environ.get('EMBED_MAX', 2_000_000))
rd = lambda p, m='r': open(os.path.join(r, p), m + ('b' if 'b' in m else ''), **({} if 'b' in m else {'encoding': 'utf8'})).read()
js = rd('build/singularity.js').replace('</script', '<\\/script')
os.makedirs(os.path.join(r, 'dist'), exist_ok=True)
for old in glob.glob(os.path.join(r, 'dist/*.sgp')): os.remove(old)
packs, big = {}, []
for p in sorted(glob.glob(os.path.join(r, 'packs/*.sgp'))):
    n, d = os.path.basename(p), open(p, 'rb').read()
    if len(d) <= EMBED_MAX: packs[n] = base64.b64encode(d).decode()
    else: shutil.copy(p, os.path.join(r, 'dist', n)); big.append((n, len(d)))
out = rd('template.html').replace('/*__ENGINE__*/', js).replace('__PACKS__', json.dumps(packs))
open(os.path.join(r, 'dist/singularity.html'), 'w', encoding='utf8').write(out)
print('dist/singularity.html: %.2f MB, %d pack tertanam' % (len(out) / 1e6, len(packs)))
for n, s in big: print('dist/%s: %.2f MB  (impor lewat tombol Data di aplikasi)' % (n, s / 1e6))
