#pragma once
#include "sms.h"
#include <vector>
#include <map>
#include <set>
#include <string>
#include <algorithm>
using std::vector;
static vector<u8> loadf(const char *f) {
  FILE *h = fopen(f, "rb");
  vector<u8> v;
  if (!h) return v;
  int c;
  while ((c = fgetc(h)) != EOF) v.push_back(c);
  fclose(h);
  return v;
}
struct Rng {
  u64 x;
  u64 n() {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x * 2685821657736338717ull;
  }
  u32 r(u32 k) { return (n() >> 20) % k; }
};
inline u32 romoff(SMS &e, u16 a) { return a < 0x400 ? a : ((u32)(e.s.bank[a >> 14] & e.bmask) << 14) | (a & 0x3fff); }
#define R(e, a) ((e).s.ram[(a) & 0x1fff])
// random but game-like pad: holds a direction for a while, jumps often
struct Pad {
  Rng g;
  u8 cur = 0xff;
  int left = 0;
  int bias;
  Pad(u64 s, int b = 70) : g{s * 7919 + 12345}, bias(b) {}
  u8 next() {
    if (left-- <= 0) {
      left = 2 + g.r(40);
      u32 k = g.r(100);
      u8 d = 0xff;
      if (k < (u32)bias) d &= ~8;
      else if (k < (u32)bias + 15) d &= ~4;
      if (g.r(5) == 0) d &= ~2;
      if (g.r(20) == 0) d &= ~1;
      if (g.r(2)) d &= ~0x10;
      if (g.r(8) == 0) d &= ~0x20;
      cur = d;
    }
    return cur;
  }
};
