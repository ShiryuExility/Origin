// Packer: TSV -> .sgp. Jalankan di mesin build mana pun (tidak perlu Emscripten).
// Format TSV mode kata kunci : kata|kata|frasa kata <TAB> jawaban1 <TAB> jawaban2 ...
// Format TSV --auto (masif)  : pertanyaan <TAB> jawaban   (semua kata + pasangan kata di pertanyaan jadi indeks)
#include "sg_format.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
using namespace sg; using namespace std;

static void lzenc(const string& in, string& out) {
  const uint8_t* s = (const uint8_t*)in.data(); size_t n = in.size(), i = 0, lit = 0;
  vector<int> ht(1 << 14, -1);
  auto ext = [&](size_t r) { while (r >= 255) { out += (char)255; r -= 255; } out += (char)r; };
  auto emit = [&](size_t le, size_t off, size_t ml) {
    size_t ll = le - lit, m = ml ? ml - 4 : 0;
    out += (char)(((ll >= 15 ? 15 : ll) << 4) | (ml ? (m >= 15 ? 15 : m) : 0));
    if (ll >= 15) ext(ll - 15);
    out.append((const char*)s + lit, ll);
    if (ml) { out += (char)(off & 255); out += (char)(off >> 8); if (m >= 15) ext(m - 15); }
  };
  while (i + 4 <= n) {
    uint32_t v; memcpy(&v, s + i, 4); uint32_t h = (v * 2654435761u) >> 18; int c = ht[h]; ht[h] = (int)i;
    if (c >= 0 && i - c < 65536 && !memcmp(s + c, s + i, 4)) {
      size_t m = 4; while (i + m < n && s[c + m] == s[i + m]) m++;
      emit(i, i - c, m);
      for (size_t k = i + 1; k < i + m && k + 4 <= n; k++) { memcpy(&v, s + k, 4); ht[(v * 2654435761u) >> 18] = (int)k; }
      i += m; lit = i;
    } else i++;
  }
  emit(n, 0, 0);
}

int main(int c, char** v) {
  bool au = false; vector<string> a;
  for (int i = 1; i < c; i++) { if (string(v[i]) == "--auto") au = true; else a.push_back(v[i]); }
  if (a.size() < 2) { fputs("pakai: sgpack [--auto] out.sgp in.tsv [in2.tsv ...]\n", stderr); return 1; }
  vector<string> ent; vector<pair<uint32_t, uint32_t>> pr;
  for (size_t f = 1; f < a.size(); f++) {
    ifstream in(a[f]); string ln;
    while (getline(in, ln)) {
      if (!ln.empty() && ln.back() == '\r') ln.pop_back();
      size_t t = ln.find('\t'); if (ln.empty() || ln[0] == '#' || t == string::npos) continue;
      string key = ln.substr(0, t), rec = ln.substr(t + 1); for (auto& ch : rec) if (ch == '\t') ch = 0x1f;
      uint32_t id = (uint32_t)ent.size(); ent.push_back(rec);
      if (au) { vector<string> tk; tokens(key.data(), key.size(), tk); for (size_t i = 0; i < tk.size(); i++) { pr.push_back({h1(tk[i]), id}); if (i + 1 < tk.size()) pr.push_back({h2(tk[i], tk[i + 1]), id}); } }
      else for (size_t s = 0; s <= key.size();) {
        size_t e = key.find('|', s); if (e == string::npos) e = key.size();
        vector<string> tk; tokens(key.data() + s, e - s, tk);
        if (tk.size() == 1) pr.push_back({h1(tk[0]), id}); else for (size_t i = 0; i + 1 < tk.size(); i++) pr.push_back({h2(tk[i], tk[i + 1]), id});
        s = e + 1;
      }
    }
  }
  sort(pr.begin(), pr.end()); pr.erase(unique(pr.begin(), pr.end()), pr.end());
  string H, O, P; uint32_t T = 0;
  for (size_t i = 0; i < pr.size();) {   // postingan: jumlah + selisih ID (varint)
    size_t j = i; while (j < pr.size() && pr[j].first == pr[i].first) j++;
    wr32(H, pr[i].first); wr32(O, (uint32_t)P.size()); putv(P, (uint32_t)(j - i));
    uint32_t prev = 0; for (size_t k = i; k < j; k++) { putv(P, pr[k].second - prev); prev = pr[k].second; }
    T++; i = j;
  }
  const uint32_t BE = 64, N = (uint32_t)ent.size(), NB = (N + BE - 1) / BE; string D, B;
  for (uint32_t b = 0; b < NB; b++) {   // jawaban: 64 entri per blok, dikompres LZ
    wr32(B, (uint32_t)D.size()); string raw, z; uint32_t e = min(N, (b + 1) * BE);
    for (uint32_t i = b * BE; i < e; i++) putv(raw, (uint32_t)ent[i].size());
    for (uint32_t i = b * BE; i < e; i++) raw += ent[i];
    lzenc(raw, z); bool lz = z.size() < raw.size();
    D += (char)(lz ? 1 : 0); putv(D, (uint32_t)raw.size()); D += lz ? z : raw;
  }
  wr32(B, (uint32_t)D.size());
  uint32_t oH = HDR, oO = oH + (uint32_t)H.size(), oP = oO + (uint32_t)O.size(), oB = oP + (uint32_t)P.size(), oD = oB + (uint32_t)B.size();
  string out; hdr_write(out, Hdr{N, T, BE, NB, oH, oO, oP, oB, oD, oD + (uint32_t)D.size()});
  out += H; out += O; out += P; out += B; out += D;
  FILE* fo = fopen(a[0].c_str(), "wb"); fwrite(out.data(), 1, out.size(), fo); fclose(fo);
  printf("%u entri, %u term, %.2f MB (indeks %.2f MB, jawaban %.2f MB)\n", N, T, out.size() / 1e6, (H.size() + O.size() + P.size()) / 1e6, (B.size() + D.size()) / 1e6);
}
