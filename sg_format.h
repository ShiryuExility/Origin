// Tata letak berkas .sgp - SATU-SATUNYA tempat format didefinisikan (dipakai engine & packer)
// [Hdr 44B][hash u32 x T][offs u32 x T][postingan][tabel blok u32 x (NB+1)][data blok]
#pragma once
#include "sg_common.h"
namespace sg {
constexpr uint32_t HDR = 44;
struct Hdr { uint32_t N, T, BE, NB, oH, oO, oP, oB, oD, len; };   // entri, term, entri/blok, jml blok, offset bagian, total byte
inline void hdr_write(std::string& o, const Hdr& h) { o += "SGP1"; for (uint32_t x : {h.N, h.T, h.BE, h.NB, h.oH, h.oO, h.oP, h.oB, h.oD, h.len}) wr32(o, x); }
inline bool hdr_read(const uint8_t* b, uint32_t len, Hdr& h) {
  if (len < HDR || memcmp(b, "SGP1", 4)) return false;
  h = {rd32(b + 4), rd32(b + 8), rd32(b + 12), rd32(b + 16), rd32(b + 20), rd32(b + 24), rd32(b + 28), rd32(b + 32), rd32(b + 36), rd32(b + 40)};
  if (h.len != len || !h.BE) return false;
  if ((uint64_t)h.oH + 4ull * h.T > h.oO || (uint64_t)h.oO + 4ull * h.T > h.oP || h.oP > h.oB ||
      (uint64_t)h.oB + 4ull * (h.NB + 1) > h.oD || h.oD > len) return false;
  return rd32(b + h.oB + 4 * h.NB) <= len - h.oD;
}
}
