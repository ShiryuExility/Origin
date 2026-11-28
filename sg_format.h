// Tata letak berkas .sgp (v2) - SATU-SATUNYA tempat format didefinisikan (dipakai engine & packer)
// [Hdr 72B][hash u32 x T][val u32 x T][postingan][ref RW*N][panjang 1B*N][kamus off u32 x (V+1)][kamus byte][tabel blok u32 x (NB+1)][data blok]
//  - val: bit31 menyala = term hanya ada di 1 entri, id = val & 0x7fffffff (tanpa postingan).
//         selain itu = offset ke postingan [jumlah, selisih id ...] (varint).
//  - ref[id]: nomor rekaman jawaban unik untuk entri id (RW byte little-endian).
//  - panjang[id]: jumlah kata pertanyaan entri id (maks 255; 0 di mode kata kunci). Skor seri -> pertanyaan lebih pendek (lebih persis) menang.
//  - rekaman jawaban = deretan token: kode 0 -> literal [panjang, byte]; kode k>0 -> kamus[k-1].
//    token = potongan teks sampai (dan termasuk) spasi / 0x1f berikutnya. 0x1f memisah varian jawaban.
//  - rekaman dikemas 64 per blok: [codec][panjang mentah][ varint panjang tiap rekaman + isi ], codec 1 = LZ.
#pragma once
#include "sg_common.h"
namespace sg {
constexpr uint32_t HDR = 72;
struct Hdr { uint32_t N, T, BE, NB, U, V, RW, oH, oO, oP, oR, oL, oV, oS, oB, oD, len; };   // entri, term, rekaman/blok, jml blok, rekaman unik, kata kamus, lebar ref, offset bagian, total byte
inline void hdr_write(std::string& o, const Hdr& h) {
  o += "SGP2";
  for (uint32_t x : {h.N, h.T, h.BE, h.NB, h.U, h.V, h.RW, h.oH, h.oO, h.oP, h.oR, h.oL, h.oV, h.oS, h.oB, h.oD, h.len}) wr32(o, x);
}
// berkas bisa datang dari mana saja (impor user): semua offset divalidasi di sini sebelum dipakai engine
inline bool hdr_read(const uint8_t* b, uint32_t len, Hdr& h) {
  if (len < HDR || memcmp(b, "SGP2", 4)) return false;
  uint32_t* f = &h.N;
  for (int i = 0; i < 17; i++) f[i] = rd32(b + 4 + 4 * i);
  if (h.len != len || !h.BE || h.RW < 1 || h.RW > 4 || h.oH < HDR) return false;
  if ((uint64_t)h.NB != ((uint64_t)h.U + h.BE - 1) / h.BE) return false;
  if ((uint64_t)h.oH + 4ull * h.T > h.oO || (uint64_t)h.oO + 4ull * h.T > h.oP || h.oP > h.oR ||
      (uint64_t)h.oR + (uint64_t)h.RW * h.N > h.oL || (uint64_t)h.oL + h.N > h.oV || (uint64_t)h.oV + 4ull * (h.V + 1) > h.oS ||
      h.oS > h.oB || (uint64_t)h.oB + 4ull * (h.NB + 1) > h.oD || h.oD > len) return false;
  if (rd32(b + h.oV + 4 * h.V) > h.oB - h.oS) return false;
  return rd32(b + h.oB + 4 * h.NB) <= len - h.oD;
}
}
