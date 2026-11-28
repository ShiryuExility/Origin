// Singularity - kode bersama engine WASM & packer (satu sumber kebenaran hash/tokenizer/kompresi)
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
namespace sg {
inline uint32_t fnv(const char* s, size_t n) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; i++) { h ^= (uint8_t)s[i]; h *= 16777619u; } return h ? h : 1; }
inline uint32_t rd32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
inline void wr32(std::string& o, uint32_t v) { o.append((const char*)&v, 4); }
inline void putv(std::string& o, uint32_t v) { while (v >= 128) { o += (char)(v | 128); v >>= 7; } o += (char)v; }
inline uint32_t getv(const uint8_t*& p, const uint8_t* e) { uint32_t v = 0; int s = 0; while (p < e) { uint8_t b = *p++; v |= (uint32_t)(b & 127) << s; if (!(b & 128) || (s += 7) > 28) break; } return v; }
// token: huruf kecil ASCII, angka, '+', byte UTF-8 dipertahankan
inline void tokens(const char* s, size_t n, std::vector<std::string>& out) {
  std::string w;
  for (size_t i = 0; i <= n; i++) {
    unsigned char c = i < n ? s[i] : ' ';
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c > 127) w += (char)c;
    else if (c >= 'A' && c <= 'Z') w += (char)(c + 32);
    else if (!w.empty()) { out.push_back(w); w.clear(); }
  }
}
inline uint32_t h1(const std::string& a) { return fnv(a.data(), a.size()); }
inline uint32_t h2(const std::string& a, const std::string& b) { std::string k = a + ' ' + b; return fnv(k.data(), k.size()); }
// dekoder LZ (format blok LZ4); codec lain bisa ditambah lewat byte codec di tiap blok
inline bool lzdec(const uint8_t* s, const uint8_t* e, uint8_t* d, uint32_t n) {
  uint8_t *o = d, *oe = d + n;
  while (o < oe) {
    if (s >= e) return false;
    uint8_t t = *s++; size_t l = t >> 4;
    if (l == 15) { uint8_t b; do { if (s >= e) return false; b = *s++; l += b; } while (b == 255); }
    if ((size_t)(e - s) < l || (size_t)(oe - o) < l) return false;
    memcpy(o, s, l); o += l; s += l;
    if (o >= oe) break;
    if (e - s < 2) return false;
    size_t off = s[0] | (s[1] << 8), m = (t & 15) + 4; s += 2;
    if ((t & 15) == 15) { uint8_t b; do { if (s >= e) return false; b = *s++; m += b; } while (b == 255); }
    if (!off || off > (size_t)(o - d) || (size_t)(oe - o) < m) return false;
    const uint8_t* r = o - off; for (size_t i = 0; i < m; i++) o[i] = r[i]; o += m;
  }
  return true;
}
}
