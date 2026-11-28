#!/usr/bin/env python3
# Gabungkan template + engine WASM (SINGLE_FILE) + semua pack jadi SATU berkas: dist/singularity.html
import base64, glob, json, os
r = os.path.dirname(os.path.abspath(__file__))
rd = lambda p, m='r': open(os.path.join(r, p), m + ('b' if 'b' in m else ''), **({} if 'b' in m else {'encoding': 'utf8'})).read()
js = rd('build/singularity.js').replace('</script', '<\\/script')
packs = {os.path.basename(p): base64.b64encode(open(p, 'rb').read()).decode() for p in sorted(glob.glob(os.path.join(r, 'packs/*.sgp')))}
out = rd('template.html').replace('/*__ENGINE__*/', js).replace('__PACKS__', json.dumps(packs))
os.makedirs(os.path.join(r, 'dist'), exist_ok=True)
open(os.path.join(r, 'dist/singularity.html'), 'w', encoding='utf8').write(out)
print('dist/singularity.html: %.2f MB, %d pack' % (len(out) / 1e6, len(packs)))
