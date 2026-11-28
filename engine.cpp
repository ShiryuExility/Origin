// Singularity engine - dikompilasi ke WASM SEKALI. Data datang dari pack (.sgp) saat runtime.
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
static string gOut, gName; static uint32_t gRot, gFb;
enum { CAP = 1 << 16, SCAN = 1 << 18 };
static uint32_t ak[CAP], asc[CAP], used[CAP];

static int tfind(const Pack& p, uint32_t h) {
  int lo = 0, hi = (int)p.T - 1;
  while (lo <= hi) { int m = (lo + hi) >> 1; uint32_t v = rd32(p.b + p.oH + 4 * m); if (v == h) return m; if (v < h) lo = m + 1; else hi = m - 1; }
  return -1;
}
struct Tm { uint32_t df; int idx, mult; };

static uint32_t pbest(const Pack& p, const vector<pair<uint32_t, int>>& q, uint32_t& bid) {
  vector<Tm> ts; const uint8_t* pe = p.b + p.oB;
  for (auto& x : q) {
    int i = tfind(p, x.first); if (i < 0) continue;
    const uint8_t* c = p.b + p.oP + rd32(p.b + p.oO + 4 * i); uint32_t df = getv(c, pe);
    if (!df || (p.N >= 1000 && (uint64_t)df * 4 > p.N)) continue;   // stopword: terlalu umum
    ts.push_back({df, i, x.second});
  }
  sort(ts.begin(), ts.end(), [](const Tm& a, const Tm& b) { return a.df < b.df; });   // kata paling langka dulu
  uint32_t nu = 0, ls = 0, li = 0;
  for (auto& t : ts) {
    const uint8_t* c = p.b + p.oP + rd32(p.b + p.oO + 4 * t.idx); uint32_t df = getv(c, pe);
    uint32_t w = (32 - __builtin_clz((p.N / df) | 1)) * t.mult, id = 0, n = df < SCAN ? df : SCAN;   // bobot ~ idf
    for (uint32_t k = 0; k < n; k++) {
      id += getv(c, pe); uint32_t key = id + 1, s = (key * 2654435761u) >> 16;
      while (ak[s] && ak[s] != key) s = (s + 1) & (CAP - 1);
      if (!ak[s]) { if (nu >= CAP * 3 / 4) continue; ak[s] = key; asc[s] = 0; used[nu++] = s; }
      asc[s] += w;
      if (asc[s] > ls || (asc[s] == ls && id < li)) { ls = asc[s]; li = id; }
    }
  }
  for (uint32_t i = 0; i < nu; i++) ak[used[i]] = 0;
  bid = li; return ls;
}

static bool getAns(Pack& p, uint32_t id, string& out) {
  uint32_t blk = id / p.BE, loc = id % p.BE; if (blk >= p.NB) return false;
  if (p.cb != (int)blk) {
    const uint8_t *s = p.b + p.oD + rd32(p.b + p.oB + 4 * blk), *e = p.b + p.oD + rd32(p.b + p.oB + 4 * (blk + 1));
    if (s >= e || e > p.b + p.len) return false;
    uint8_t codec = *s++; uint32_t raw = getv(s, e); if (raw > (1u << 26)) return false;
    p.buf.resize(raw);
    if (codec == 0) { if ((uint32_t)(e - s) < raw) return false; memcpy(p.buf.data(), s, raw); }
    else if (codec != 1 || !lzdec(s, e, p.buf.data(), raw)) return false;
    p.cb = (int)blk;
  }
  const uint8_t *q = p.buf.data(), *qe = q + p.buf.size();
  uint32_t cnt = min(p.BE, p.N - blk * p.BE), skip = 0, len = 0;
  for (uint32_t i = 0; i < cnt; i++) { uint32_t l = getv(q, qe); if (i < loc) skip += l; else if (i == loc) len = l; }
  if (q + skip + len > qe) return false;
  out.assign((const char*)q + skip, len); return true;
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
// Daftarkan modul data. Pointer harus tetap hidup (JS: _malloc, jangan di-free). Return id pack, atau -1 jika rusak.
EMSCRIPTEN_KEEPALIVE int sg_pack_add(const uint8_t* b, uint32_t len) {
  Hdr h; if (!hdr_read(b, len, h)) return -1;
  Pack p; static_cast<Hdr&>(p) = h; p.b = b;
  packs.push_back(move(p)); return (int)packs.size() - 1;
}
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
