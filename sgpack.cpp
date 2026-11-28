// Packer v2: TSV -> .sgp. Jalankan di mesin build mana pun (tidak perlu Emscripten).
// Format TSV mode kata kunci : kata|kata|frasa kata <TAB> jawaban1 <TAB> jawaban2 ...
// Format TSV --auto (masif)  : pertanyaan <TAB> jawaban   (kata + pasangan kata di pertanyaan jadi indeks)
// Opsi --auto:
//   --cap K  pertanyaan identik (setelah dinormalisasi) digabung jadi 1 entri dengan maks K varian jawaban (default 16, 0 = tanpa batas)
//   --bg K   pasangan kata yang hanya muncul di 1 entri dibuang kecuali kedua katanya muncul >= K kali (default otomatis; 1 = simpan semua)
// Jawaban identik disimpan sekali, teksnya dikode lewat kamus kata, lalu dikompres LZ per blok.
#include "sg_format.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <unordered_map>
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

static uint64_t fnv64(const string& s) { uint64_t h = 1469598103934665603ull; for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; } return h; }

struct Ent { string key, rec; uint32_t nv; };   // key: pertanyaan ternormalisasi (auto) / pola mentah (kata kunci); rec: varian jawaban dipisah 0x1f

static bool hasVar(const string& r, const char* v, size_t n) {
  for (size_t s = 0; s <= r.size();) {
    size_t e = r.find((char)0x1f, s); if (e == string::npos) e = r.size();
    if (e - s == n && !memcmp(r.data() + s, v, n)) return true;
    s = e + 1;
  }
  return false;
}
static void addVars(Ent& e, const string& rec, uint32_t cap) {
  for (size_t s = 0; s <= rec.size();) {
    size_t t = rec.find((char)0x1f, s); if (t == string::npos) t = rec.size();
    if (t > s) {
      if (cap && e.nv >= cap) return;
      if (!hasVar(e.rec, rec.data() + s, t - s)) { if (!e.rec.empty()) e.rec += (char)0x1f; e.rec.append(rec, s, t - s); e.nv++; }
    }
    s = t + 1;
  }
}
// token jawaban: sampai (dan termasuk) spasi / 0x1f berikutnya
template <class F> static void atok(const string& r, F f) {
  for (size_t i = 0; i < r.size();) {
    size_t j = i; while (j < r.size() && r[j] != ' ' && r[j] != (char)0x1f) j++;
    if (j < r.size()) j++;
    f(r.substr(i, j - i)); i = j;
  }
}

typedef vector<pair<uint32_t, uint32_t>> Pairs;
static void uniq(Pairs& p) { sort(p.begin(), p.end()); p.erase(unique(p.begin(), p.end()), p.end()); }

int main(int c, char** v) {
  bool au = false; uint32_t cap = 16, bgArg = 0; vector<string> a;
  for (int i = 1; i < c; i++) {
    string s = v[i];
    if (s == "--auto") au = true;
    else if (s == "--cap" && i + 1 < c) cap = (uint32_t)atoi(v[++i]);
    else if (s == "--bg" && i + 1 < c) bgArg = (uint32_t)atoi(v[++i]);
    else a.push_back(s);
  }
  if (a.size() < 2) { fputs("pakai: sgpack [--auto] [--cap K] [--bg K] out.sgp in.tsv [in2.tsv ...]\n", stderr); return 1; }

  // ---- 1. baca TSV -> entri
  vector<Ent> ent; unordered_map<uint64_t, uint32_t> qm; size_t lines = 0;
  for (size_t f = 1; f < a.size(); f++) {
    ifstream in(a[f]); string ln;
    while (getline(in, ln)) {
      if (!ln.empty() && ln.back() == '\r') ln.pop_back();
      size_t t = ln.find('\t'); if (ln.empty() || ln[0] == '#' || t == string::npos || t + 1 >= ln.size()) continue;
      string key = ln.substr(0, t), rec = ln.substr(t + 1); for (auto& ch : rec) if (ch == '\t') ch = 0x1f;
      lines++;
      if (!au) { uint32_t nv = 1; for (char ch : rec) nv += ch == 0x1f; ent.push_back({key, rec, nv}); continue; }
      vector<string> tk; tokens(key.data(), key.size(), tk); if (tk.empty()) continue;
      string nk; for (size_t i = 0; i < tk.size(); i++) { if (i) nk += ' '; nk += tk[i]; }
      uint64_t h = fnv64(nk); auto it = qm.find(h);
      if (it != qm.end() && ent[it->second].key == nk) addVars(ent[it->second], rec, cap);
      else { if (it == qm.end()) qm[h] = (uint32_t)ent.size(); ent.push_back({nk, "", 0}); addVars(ent.back(), rec, cap); }
    }
  }
  qm.clear();
  const uint32_t N = (uint32_t)ent.size();

  // ---- 2. indeks: (hash term, id entri)
  Pairs pr;
  if (!au) {
    for (uint32_t id = 0; id < N; id++) {
      const string& key = ent[id].key;
      for (size_t s = 0; s <= key.size();) {
        size_t e = key.find('|', s); if (e == string::npos) e = key.size();
        vector<string> tk; tokens(key.data() + s, e - s, tk);
        if (tk.size() == 1) pr.push_back({h1(tk[0]), id}); else for (size_t i = 0; i + 1 < tk.size(); i++) pr.push_back({h2(tk[i], tk[i + 1]), id});
        s = e + 1;
      }
    }
    uniq(pr);
  } else {
    for (uint32_t id = 0; id < N; id++) { vector<string> tk; tokens(ent[id].key.data(), ent[id].key.size(), tk); for (auto& w : tk) pr.push_back({h1(w), id}); }
    uniq(pr);
    vector<uint32_t> uh, ud;   // kata unik + df
    for (size_t i = 0; i < pr.size();) { size_t j = i; while (j < pr.size() && pr[j].first == pr[i].first) j++; uh.push_back(pr[i].first); ud.push_back((uint32_t)(j - i)); i = j; }
    auto dfOf = [&](uint32_t h) { return ud[lower_bound(uh.begin(), uh.end(), h) - uh.begin()]; };
    struct Bg { uint32_t h, id, mu; };
    vector<Bg> bg;
    for (uint32_t id = 0; id < N; id++) {
      vector<string> tk; tokens(ent[id].key.data(), ent[id].key.size(), tk);
      for (size_t i = 0; i + 1 < tk.size(); i++) bg.push_back({h2(tk[i], tk[i + 1]), id, min(dfOf(h1(tk[i])), dfOf(h1(tk[i + 1])))});
    }
    sort(bg.begin(), bg.end(), [](const Bg& x, const Bg& y) { return x.h != y.h ? x.h < y.h : x.id < y.id; });
    const uint32_t thr = bgArg ? bgArg : (N < 50000 ? 1 : max(16u, N / 4096));
    size_t kept = 0, total = 0;
    for (size_t i = 0; i < bg.size();) {
      size_t j = i; uint32_t df = 0, last = ~0u;
      while (j < bg.size() && bg[j].h == bg[i].h) { if (bg[j].id != last) { df++; last = bg[j].id; } j++; }
      total++;
      if (df >= 2 || bg[i].mu >= thr) { kept++; last = ~0u; for (size_t k = i; k < j; k++) if (bg[k].id != last) { pr.push_back({bg[k].h, bg[k].id}); last = bg[k].id; } }
      i = j;
    }
    fprintf(stderr, "pasangan kata: %zu unik, disimpan %zu (ambang df-kata >= %u)\n", total, kept, thr);
    bg.clear(); bg.shrink_to_fit(); uniq(pr);
  }
  string H, O, P; uint32_t T = 0;
  for (size_t i = 0; i < pr.size();) {   // df==1: id disimpan langsung di tabel; selain itu postingan jumlah + selisih ID (varint)
    size_t j = i; while (j < pr.size() && pr[j].first == pr[i].first) j++;
    wr32(H, pr[i].first);
    if (j - i == 1) wr32(O, 0x80000000u | pr[i].second);
    else { wr32(O, (uint32_t)P.size()); putv(P, (uint32_t)(j - i)); uint32_t prev = 0; for (size_t k = i; k < j; k++) { putv(P, pr[k].second - prev); prev = pr[k].second; } }
    T++; i = j;
  }
  pr.clear(); pr.shrink_to_fit();

  // ---- 3. jawaban: dedupe -> kamus kata -> blok LZ
  vector<string> urec; unordered_map<uint64_t, uint32_t> um; vector<uint32_t> ref(N); string Ln(N, '\0');
  for (uint32_t id = 0; id < N; id++) {
    if (au) { vector<string> tk; tokens(ent[id].key.data(), ent[id].key.size(), tk); Ln[id] = (char)min<size_t>(tk.size(), 255); }
    const string& r = ent[id].rec; uint64_t h = fnv64(r); auto it = um.find(h);
    if (it != um.end() && urec[it->second] == r) ref[id] = it->second;
    else { ref[id] = (uint32_t)urec.size(); if (it == um.end()) um[h] = ref[id]; urec.push_back(r); }
  }
  um.clear(); ent.clear(); ent.shrink_to_fit();
  const uint32_t U = (uint32_t)urec.size();
  unordered_map<string, uint32_t> cm;
  for (auto& r : urec) atok(r, [&](const string& t) { cm[t]++; });
  vector<pair<uint32_t, const string*>> dv;
  for (auto& kv : cm) if (kv.second >= 3) dv.push_back({kv.second, &kv.first});
  sort(dv.begin(), dv.end(), [](const pair<uint32_t, const string*>& x, const pair<uint32_t, const string*>& y) { return x.first != y.first ? x.first > y.first : *x.second < *y.second; });
  for (auto& kv : cm) kv.second = 0;
  string Vo, Sb; const uint32_t V = (uint32_t)dv.size();
  for (uint32_t i = 0; i < V; i++) { cm[*dv[i].second] = i + 1; wr32(Vo, (uint32_t)Sb.size()); Sb += *dv[i].second; }
  wr32(Vo, (uint32_t)Sb.size());
  const uint32_t BE = 64, NB = (U + BE - 1) / BE; string D, B; size_t rawAns = 0;
  for (uint32_t b = 0; b < NB; b++) {
    wr32(B, (uint32_t)D.size()); string raw, body, z; uint32_t e = min(U, (b + 1) * BE);
    for (uint32_t i = b * BE; i < e; i++) {
      string enc; rawAns += urec[i].size();
      atok(urec[i], [&](const string& t) { uint32_t k = cm[t]; if (k) putv(enc, k); else { putv(enc, 0); putv(enc, (uint32_t)t.size()); enc += t; } });
      putv(raw, (uint32_t)enc.size()); body += enc;
    }
    raw += body; lzenc(raw, z); bool lz = z.size() < raw.size();
    D += (char)(lz ? 1 : 0); putv(D, (uint32_t)raw.size()); D += lz ? z : raw;
  }
  wr32(B, (uint32_t)D.size());
  const uint32_t RW = U <= 0x100 ? 1 : U <= 0x10000 ? 2 : U <= 0x1000000 ? 3 : 4; string R;
  for (uint32_t id = 0; id < N; id++) for (uint32_t k = 0; k < RW; k++) R += (char)(ref[id] >> (8 * k));

  // ---- 4. rakit berkas
  uint32_t oH = HDR, oO = oH + (uint32_t)H.size(), oP = oO + (uint32_t)O.size(), oR = oP + (uint32_t)P.size(), oL = oR + (uint32_t)R.size(), oV = oL + (uint32_t)Ln.size(),
           oS = oV + (uint32_t)Vo.size(), oB = oS + (uint32_t)Sb.size(), oD = oB + (uint32_t)B.size();
  string out; hdr_write(out, Hdr{N, T, BE, NB, U, V, RW, oH, oO, oP, oR, oL, oV, oS, oB, oD, oD + (uint32_t)D.size()});
  out += H; out += O; out += P; out += R; out += Ln; out += Vo; out += Sb; out += B; out += D;
  FILE* fo = fopen(a[0].c_str(), "wb"); if (!fo) { perror(a[0].c_str()); return 1; } fwrite(out.data(), 1, out.size(), fo); fclose(fo);
  printf("%zu baris -> %u entri, %u jawaban unik (mentah %.2f MB), %u term, %u kata kamus\n", lines, N, U, rawAns / 1e6, T, V);
  printf("%.2f MB total | indeks %.2f MB (tabel %.2f, postingan %.2f) | ref %.2f MB | kamus %.2f MB | jawaban %.2f MB\n", out.size() / 1e6,
         (H.size() + O.size() + P.size()) / 1e6, (H.size() + O.size()) / 1e6, P.size() / 1e6, R.size() / 1e6, (Vo.size() + Sb.size()) / 1e6, (B.size() + D.size()) / 1e6);
}
