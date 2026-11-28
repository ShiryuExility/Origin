#!/bin/bash
# Pipeline: *.tsv -> packs/*.sgp ; engine -> WASM (SINGLE_FILE) ; bundel -> dist/singularity.html (+ dist/*.sgp untuk pack besar)
#   ./build.sh        semua (butuh Emscripten)
#   ./build.sh data   hanya data + bundel (pakai build/singularity.js yang sudah ada)
# Nama data: x.tsv = mode kata kunci, x.auto.tsv = mode masif (--auto)
# Opsi packer lewat env SGFLAGS, mis: SGFLAGS="--cap 8" ./build.sh data   (lihat sgpack.cpp)
# Pack > 2 MB tidak ditanam di HTML; salin dist/x.sgp ke HP lalu impor lewat tombol "Data" (disimpan di IndexedDB).
set -e; cd "$(dirname "$0")"; mkdir -p build dist packs
g++ -O2 -std=c++17 sgpack.cpp -o build/sgpack
rm -f packs/*.sgp
for f in *.tsv; do n=$(basename "$f" .tsv); a=""; case "$n" in *.auto) a="--auto";; esac; build/sgpack $a $SGFLAGS "packs/${n%.auto}.sgp" "$f"; done
if [ "$1" != data ]; then
  emcc engine.cpp -O3 -flto -std=c++17 -fno-exceptions -fno-rtti -o build/singularity.js \
    -s SINGLE_FILE=1 -s WASM=1 -s MODULARIZE=1 -s EXPORT_NAME=SingularityModule \
    -s EXPORTED_FUNCTIONS=_sg_reply,_sg_pack_add,_sg_reset,_sg_count,_malloc,_free \
    -s EXPORTED_RUNTIME_METHODS=cwrap,HEAPU8 \
    -s ENVIRONMENT=web -s FILESYSTEM=0 -s ASSERTIONS=0 -s MALLOC=emmalloc \
    -s ALLOW_MEMORY_GROWTH=1 -s INITIAL_MEMORY=16MB -s MAXIMUM_MEMORY=2GB -s STACK_SIZE=256KB
fi
python3 bundle.py
