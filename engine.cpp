// Singularity engine v2 - dikompilasi ke WASM SEKALI. Data datang dari pack (.sgp) saat runtime.
// Pencarian dibatasi anggaran (BUDGET postingan per query) supaya waktu query tetap kecil walau datanya jutaan.
#include "sg_format.h"
#include <algorithm>
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#include <cstdio>
#include <iostream>
#endif
using namespace sg; using namespace std;

struct Pack : Hdr { const uint8_t* b = nullptr; int cb = -1; vector<uint8_t> buf; };
static vector<Pack> packs;
static string gOut, gName; static uint32_t gRot, gFb, gRng = 2463534242u;
enum { CAP = 1 << 17, BUDGET = 1 << 16, MAXTOK = 48 };   // tabel kandidat 128K slot; maks 64K postingan dipindai per query per pack
static uint32_t ak[CAP], asc[CAP], used[CAP];
static uint32_t rnd() { gRng ^= gRng << 13; gRng ^= gRng >> 17; gRng ^= gRng << 5; return gRng; }

static int tfind(const Pack& p, uint32_t h) {
  int lo = 0, hi = (int)p.T - 1;
  while (lo <= hi) { int m = (lo + hi) >> 1; uint32_t v = rd32(p.b + p.oH + 4 * m); if (v == h) return m; if (v < h) lo = m + 1; else hi = m - 1; }
  return -1;
}
struct Tm { uint32_t df, one; const uint8_t* c; int mult; };

static uint32_t pbest(const Pack& p, const vector<pair<uint32_t, int>>& q, uint32_t& bid) {
  vector<Tm> ts; const uint8_t* pe = p.b + p.oR; const uint32_t pl = p.oR - p.oP;
  for (size_t qi = 0; qi < q.size(); qi++) {
    bool dup = false; for (size_t k = 0; k < qi; k++) if (q[k].first == q[qi].first) { dup = true; break; }
    if (dup) continue;
    int i = tfind(p, q[qi].first); if (i < 0) continue;
    uint32_t v = rd32(p.b + p.oO + 4 * i); Tm t{0, 0, nullptr, q[qi].second};
    if (v & 0x80000000u) { t.df = 1; t.one = v & 0x7fffffffu; }
    else { if (v >= pl) continue; const uint8_t* c = p.b + p.oP + v; t.df = getv(c, pe); t.c = c; }
    if (!t.df || (p.N >= 1000 && (uint64_t)t.df * 4 > p.N)) continue;   // stopword: terlalu umum
    ts.push_back(t);
  }
  sort(ts.begin(), ts.end(), [](const Tm& a, const Tm& b) { return a.df != b.df ? a.df < b.df : a.mult > b.mult; });   // kata paling langka dulu
  uint32_t nu = 0, spent = 0;
  for (size_t k = 0; k < ts.size(); k++) {
    const Tm& t = ts[k];
    if (k && spent + t.df > BUDGET) break;   // sisanya makin umum & mahal: lewati (bobotnya kecil)
    uint32_t n = t.df < (uint32_t)BUDGET ? t.df : (uint32_t)BUDGET, w = (32 - __builtin_clz((p.N / t.df) | 1)) * t.mult, id = 0; spent += n;   // bobot ~ idf
    const uint8_t* c = t.c;
    for (uint32_t j = 0; j < n; j++) {
      if (c) id += getv(c, pe); else id = t.one;
      if (id >= p.N) continue;
      uint32_t key = id + 1, s = (key * 2654435761u) >> 15;
      while (ak[s] && ak[s] != key) s = (s + 1) & (CAP - 1);
      if (!ak[s]) { if (nu >= CAP * 3 / 4) continue; ak[s] = key; asc[s] = 0; used[nu++] = s; }
      asc[s] += w;
    }
  }
  // skor tertinggi; seri -> pertanyaan lebih pendek (lebih persis) menang; masih seri -> acak merata (reservoir) supaya jawaban bervariasi
  uint32_t ls = 0, li = 0, nt = 0, ll = 0;
  for (uint32_t i = 0; i < nu; i++) {
    uint32_t s = used[i], sc = asc[s];
    if (sc < ls) continue;
    uint32_t id = ak[s] - 1, l = p.b[p.oL + id];
    if (sc > ls || l < ll) { ls = sc; li = id; ll = l; nt = 1; } else if (l == ll && rnd() % ++nt == 0) li = id;
  }
  for (uint32_t i = 0; i < nu; i++) ak[used[i]] = 0;
  bid = li; return ls;
}

// rekaman jawaban untuk entri id -> teks (kamus kata + literal), aman terhadap pack rusak
static bool getAns(Pack& p, uint32_t id, string& out) {
  if (id >= p.N) return false;
  const uint8_t* r = p.b + p.oR + (size_t)id * p.RW; uint32_t u = 0;
  for (uint32_t k = 0; k < p.RW; k++) u |= (uint32_t)r[k] << (8 * k);
  if (u >= p.U) return false;
  uint32_t blk = u / p.BE, loc = u % p.BE; if (blk >= p.NB) return false;
  if (p.cb != (int)blk) {
    const uint8_t *s = p.b + p.oD + rd32(p.b + p.oB + 4 * blk), *e = p.b + p.oD + rd32(p.b + p.oB + 4 * (blk + 1));
    if (s >= e || e > p.b + p.len) return false;
    uint8_t codec = *s++; uint32_t raw = getv(s, e); if (raw > (1u << 24)) return false;
    p.cb = -1; p.buf.resize(raw);
    if (codec == 0) { if ((uint32_t)(e - s) < raw) return false; memcpy(p.buf.data(), s, raw); }
    else if (codec != 1 || !lzdec(s, e, p.buf.data(), raw)) return false;
    p.cb = (int)blk;
  }
  const uint8_t *q = p.buf.data(), *qe = q + p.buf.size();
  uint32_t cnt = min(p.BE, p.U - blk * p.BE); uint64_t skip = 0, len = 0;
  for (uint32_t i = 0; i < cnt; i++) { uint32_t l = getv(q, qe); if (i < loc) skip += l; else if (i == loc) len = l; }
  if ((uint64_t)(q - p.buf.data()) + skip + len > p.buf.size()) return false;
  const uint8_t *s = q + skip, *e = s + len; out.clear();
  while (s < e) {
    uint32_t k = getv(s, e);
    if (!k) { uint32_t l = getv(s, e); if (l > (uint32_t)(e - s)) return false; out.append((const char*)s, l); s += l; }
    else {
      if (--k >= p.V) return false;
      uint32_t a = rd32(p.b + p.oV + 4 * k), z = rd32(p.b + p.oV + 4 * k + 4);
      if (a > z || z > p.oB - p.oS) return false;
      out.append((const char*)p.b + p.oS + a, z - a);
    }
  }
  return true;
}

static bool grab(const string& t, const char* key, string& out) {
  size_t p = t.find(key); if (p == string::npos) return false;
  p += strlen(key); size_t e = t.find(' ', p); if (e == string::npos || e == p) return false;
  out = t.substr(p, e - p); return true;
}
static const char* kFb[] = {"Hmm, gw belum nangkep. Coba pakai kata kunci lain, atau ketik 'help'.", "Kata-kata itu belum ada di data gw. Coba tulis lebih simpel.", "Gw cuma ngerti lewat kata kunci. Coba topik lain."};

static const char* reply(const string& in) {
  vector<string> tk; tokens(in.data(), in.size(), tk);
  if (tk.empty()) { gOut = "Ketik sesuatu dulu ya."; return gOut.c_str(); }
  if (tk.size() > MAXTOK) tk.resize(MAXTOK);
  string j = " "; for (auto& w : tk) j += w + " ";
  string nm; bool ask = j.find(" nama gw siapa ") != string::npos || j.find(" siapa nama gw ") != string::npos || j.find(" who am i ") != string::npos;
  if (!ask && (grab(j, " nama gw ", nm) || grab(j, " nama gue ", nm) || grab(j, " nama aku ", nm) || grab(j, " panggil gw ", nm) || grab(j, " my name is ", nm))) {
    nm[0] = (char)toupper((unsigned char)nm[0]); gName = nm; gOut = "Salam kenal, " + gName + "!"; return gOut.c_str();
  }
  if (ask) { gOut = gName.empty() ? "Gw belum tau nama lu. Ketik 'nama gw ...' ya." : "Nama lu " + gName + "."; return gOut.c_str(); }
  vector<pair<uint32_t, int>> q;
  for (size_t i = 0; i < tk.size(); i++) { q.push_back({h1(tk[i]), 1}); if (i + 1 < tk.size()) q.push_back({h2(tk[i], tk[i + 1]), 2}); }
  uint32_t bs = 0, bid = 0; int bp = -1;
  for (size_t i = 0; i < packs.size(); i++) { uint32_t id, s = pbest(packs[i], q, id); if (s > bs) { bs = s; bid = id; bp = (int)i; } }
  string a;
  if (bp >= 0 && bs >= 2 && getAns(packs[bp], bid, a)) {
    size_t cnt = 1; for (char c : a) cnt += c == 0x1f;
    size_t k = gRot++ % cnt, s = 0; while (k--) s = a.find((char)0x1f, s) + 1;
    size_t e = a.find((char)0x1f, s); gOut = a.substr(s, e == string::npos ? e : e - s);
  } else gOut = kFb[gFb++ % 3];
  return gOut.c_str();
}

extern "C" {
// Daftarkan modul data. Pointer harus tetap hidup sampai sg_reset (JS: _malloc, jangan di-free dulu). Return id pack, atau -1 jika rusak / bukan SGP2.
EMSCRIPTEN_KEEPALIVE int sg_pack_add(const uint8_t* b, uint32_t len) {
  Hdr h; if (!hdr_read(b, len, h)) return -1;
  Pack p; static_cast<Hdr&>(p) = h; p.b = b;
  packs.push_back(std::move(p)); return (int)packs.size() - 1;
}
// Lepas semua pack (setelah ini JS boleh _free pointer-nya). Dipakai saat data diganti / dihapus.
EMSCRIPTEN_KEEPALIVE void sg_reset() { packs.clear(); }
EMSCRIPTEN_KEEPALIVE uint32_t sg_count() { uint64_t n = 0; for (auto& p : packs) n += p.N; return (uint32_t)n; }
EMSCRIPTEN_KEEPALIVE const char* sg_reply(const char* in) { return reply(in ? in : ""); }
}

#ifndef __EMSCRIPTEN__
int main(int c, char** v) {
  static vector<vector<uint8_t>> keep;
  for (int i = 1; i < c; i++) {
    FILE* f = fopen(v[i], "rb"); if (!f) continue; fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    keep.emplace_back(n); if (fread(keep.back().data(), 1, n, f) != (size_t)n) {} fclose(f);
    if (sg_pack_add(keep.back().data(), (uint32_t)n) < 0) fprintf(stderr, "pack rusak: %s\n", v[i]);
  }
  fprintf(stderr, "%u data\n", sg_count());
  string l; while (getline(cin, l)) cout << sg_reply(l.c_str()) << "\n";
}
#endif
