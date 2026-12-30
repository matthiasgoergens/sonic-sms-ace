// Recorded pictures of an NES game with switched graphics banks -> byte stream for the player.
// The picture is the top 192 lines, the full height of the Master System's screen. Sprites are 8x16.
#pragma once
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include "../nes/cap.h"
#include "colours.h"
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
struct Conv3 {
  const u8 *chr;
  std::vector<u8> out;
  std::vector<size_t> marks;
  u16 nt[32][28];
  u8 cram[32], sat[64][3];
  int satn = -1, r8 = -1, r9 = -1, r1 = -1, r0 = -1, psgt[3] = {-1, -1, -1}, psgv[4] = {-1, -1, -1, -1}, psgn = -1;
  long tiles = 0, maxf = 0;
  int drop = 0;
  int budget = 1 << 30;
  struct Slot {
    u32 key = ~0u;
    long used = -1;
  };
  Slot sl[448];
  std::map<u32, int> idx;
  long fr = 0;
  std::vector<int> can, canp; // same picture, same number: the game keeps copies of still tiles in every animation bank
  Conv3(const u8 *c) : chr(c), can(8192), canp(8192) {
    std::map<std::string, int> a, b;
    for (int i = 0; i < 8192; i++) can[i] = a.emplace(std::string((const char *)c + i * 16, 16), i).first->second;
    for (int i = 0; i < 8192; i += 2) canp[i] = b.emplace(std::string((const char *)c + i * 16, 32), i).first->second;
    memset(nt, 0xff, sizeof nt);
    memset(cram, 0xff, sizeof cram);
    memset(sat, 0xff, sizeof sat);
  }
  void ch(u16 a, const u8 *d, int n) {
    while (n >= 16) {
      int q = std::min(n / 8, 63);
      out.push_back(0xC0 | q);
      out.push_back(a & 255);
      out.push_back(a >> 8);
      out.insert(out.end(), d, d + q * 8);
      d += q * 8;
      n -= q * 8;
      a += q * 8;
    }
    while (n > 0) {
      int k = n > 63 ? 63 : n;
      out.push_back(k);
      out.push_back(a & 255);
      out.push_back(a >> 8);
      out.insert(out.end(), d, d + k);
      d += k;
      n -= k;
      a += k;
    }
  }
  void reg(int r, int v) {
    out.push_back(0x81);
    out.push_back(v);
    out.push_back(0x80 | r);
  }
  // key: tile number in the picture rom (13 bits) | palette<<13 | flips<<15 | sprite pair<<17 | single<<18
  void row8(const u8 *c, int s, int p, bool hf, u8 *b) {
    b[0] = b[1] = b[2] = b[3] = 0;
    for (int x = 0; x < 8; x++) {
      int X = hf ? x : 7 - x;
      int v = (c[s] >> X & 1) | (c[s + 8] >> X & 1) << 1;
      int o = v ? p * 3 + v : 0;
      for (int q = 0; q < 4; q++) b[q] |= (o >> q & 1) << (7 - x);
    }
  }
  int pix(u32 k, u8 *t) {
    const u8 *c = chr + (k & 0x1fff) * 16;
    int p = k >> 13 & 3;
    bool hf = k >> 15 & 1, vf = k >> 16 & 1, sp = k >> 17 & 1;
    int h = sp ? 16 : 8;
    for (int y = 0; y < h; y++) {
      int s = vf ? h - 1 - y : y;
      if (sp && (k >> 18 & 1)) {
        if (y >= 8) {
          memset(t + y * 4, 0, 4);
          continue;
        }
        s = vf ? 7 - y : y;
      }
      row8(c + (s >> 3) * 16, s & 7, p, hf, t + y * 4);
    }
    return h * 4;
  }
  int slot(u32 k, bool load) {
    auto it = idx.find(k);
    if (it != idx.end()) {
      sl[it->second].used = fr;
      return it->second;
    }
    if (!load) return -1;
    bool sp = k >> 17 & 1;
    int lo = sp ? 256 : 0, hi = sp ? 448 : 256, st = sp ? 2 : 1, b = -1;
    for (int i = lo; i < hi; i += st)
      if (sl[i].key == ~0u) {
        b = i;
        break;
      }
    if (b < 0)
      for (int i = lo; i < hi; i += st)
        if (sl[i].used < fr - 1 && (b < 0 || sl[i].used < sl[b].used)) b = i;
    if (b < 0) {
      drop++;
      return -1;
    }
    if (sl[b].key != ~0u) idx.erase(sl[b].key);
    sl[b].key = k;
    sl[b].used = fr;
    idx[k] = b;
    u8 t[64];
    int n = pix(k, t);
    ch(0x4000 | b * 32, t, n);
    tiles++;
    return b;
  }
  bool blank(u32 k) {
    const u8 *t = chr + (k & 0x1fff) * 16;
    for (int i = 0; i < 16; i++)
      if (t[i]) return false;
    return true;
  }
  // The NES draws a new column of the level only when it is about to come into view, and its colours come 16 pixels wide, so its right
  // edge shows wrong tiles and colours for a few pictures. The Master System has colours for every tile, so take such a column from the
  // first later picture in which it is further in. The graphics banks stay those of the picture itself, so animated tiles keep their pace.
  const Cap3 *all = nullptr;
  std::vector<int> scroll, scene;
  void pictures(const Cap3 *c, size_t n) {
    all = c;
    scroll.assign(n, 0);
    scene.assign(n, 0);
    for (size_t i = 1; i < n; i++) {
      int d = ((c[i].X - c[i - 1].X + 384) & 255) - 128;
      bool cut = std::abs(d) > 16 || !c[i].on || !c[i - 1].on || c[i].mir != c[i - 1].mir;
      scene[i] = scene[i - 1] + cut;
      scroll[i] = scroll[i - 1] + (cut ? 0 : d);
    }
  }
  const Cap3 &settled(const Cap3 &c, int X) {
    int x = X - c.X;
    size_t i = &c - all;
    if (!all || x < 225) return c;
    for (size_t j = i; j < scroll.size() && scene[j] == scene[i]; j++)
      if (x - (scroll[j] - scroll[i]) < 225) return all[j];
    return c;
  }
  u32 bgkey(const Cap3 &c, int X, int R) {
    const Cap3 &q = settled(c, X);
    X &= 511;
    R %= 60;
    int n = c.mir ? (R >= 30) : (X >> 8), r = R % 30, col = (X & 255) >> 3;
    const u8 *m = q.nt[n];
    int a = m[0x3C0 + (r >> 2) * 8 + (col >> 2)] >> (((r & 2) << 1) | (col & 2)) & 3;
    int t = m[r * 32 + col] + (c.bghi ? 256 : 0);
    u32 k = (u32)c.bank[t >> 6] * 64 + (t & 63);
    if (blank(k)) return 0x80000;
    return (u32)can[k] | (u32)a << 13;
  }
  // colour of the sprite at a place, plus 64 if it stands behind the background, or -1
  int sprite(const Cap3 &c, int sx, int sy) {
    for (int i = 0; i < 64; i++) {
      const u8 *o = c.oam + i * 4;
      int x = sx - o[3], y = sy - o[0] - 1, h = c.h16 ? 16 : 8;
      if (x < 0 || x > 7 || y < 0 || y >= h) continue;
      if (o[2] & 0x40) x = 7 - x;
      if (o[2] & 0x80) y = h - 1 - y;
      int t = c.h16 ? (o[1] & 0xFE) + ((o[1] & 1) ? 256 : 0) + (y >> 3) : o[1] + (c.sprhi ? 256 : 0);
      const u8 *g = chr + ((u32)c.bank[t >> 6] * 64 + (t & 63)) * 16;
      int p = (g[y & 7] >> (7 - x) & 1) | (g[(y & 7) + 8] >> (7 - x) & 1) << 1;
      if (p) return (c.pal[16 + (o[2] & 3) * 4 + p] & 63) + ((o[2] & 0x20) ? 64 : 0);
    }
    return -1;
  }
  // the same for a recorded picture (NES colours), to have something right to compare with: only background pixels change
  void mend(const Cap3 &c, u8 *f) {
    if (!all || !c.on) return;
    for (int l = (c.X + 225) >> 3; l <= (c.X + 255) >> 3; l++) {
      const Cap3 &q = settled(c, l * 8);
      if (&q == &c) continue;
      for (int r = c.Y >> 3; r <= (c.Y + 191) >> 3; r++) {
        auto pix = [&](const Cap3 &from, int x, int y) {
          int R = r % 60, X = (l * 8) & 511, n = c.mir ? R >= 30 : X >> 8, row = R % 30, col = (X & 255) >> 3;
          const u8 *m = from.nt[n];
          int a = m[0x3C0 + (row >> 2) * 8 + (col >> 2)] >> (((row & 2) << 1) | (col & 2)) & 3,
              t = m[row * 32 + col] + (c.bghi ? 256 : 0);
          const u8 *g = chr + ((u32)c.bank[t >> 6] * 64 + (t & 63)) * 16;
          int p = (g[y] >> (7 - x) & 1) | (g[y + 8] >> (7 - x) & 1) << 1;
          return p ? c.pal[a * 4 + p] : c.pal[0];
        };
        for (int y = 0; y < 8; y++)
          for (int x = 0; x < 8; x++) {
            int sx = l * 8 + x - c.X, sy = r * 8 + y - c.Y;
            if (sx < 0 || sx > 255 || sy < 0 || sy > 191) continue;
            u8 &z = f[sy * 256 + sx];
            // the first sprite decides, as on the NES: in front it stays, behind it shows only where the background is empty
            int o = c.pal[0] & 63, now = pix(q, x, y), sp = sprite(c, sx, sy), was = pix(c, x, y) & 63;
            if (sp >= 0 && sp < 64 && sp == (z & 63)) continue;
            if (sp >= 64 && (sp & 63) == (z & 63) && (now & 63) == o) continue;
            if ((z & 63) == was || (sp >= 64 && (sp & 63) == (z & 63))) z = now;
          }
      }
    }
  }
  struct S {
    int x, y;
    u32 k;
    bool beh;
  };
  struct Want {
    u32 key[32][28];
    u8 vis[32][28], pri[32][28];
    std::vector<S> sp;
    bool m;
  };
  Want want(const Cap3 &c) {
    Want w;
    memset(w.vis, 0, sizeof w.vis);
    memset(w.pri, 0, sizeof w.pri);
    w.m = !c.left || (c.X & 7);
    int a = (c.X + (w.m ? 8 : 0)) >> 3, b = (c.X + 255) >> 3, r0 = c.Y >> 3, r1 = (c.Y + 191) >> 3;
    for (int l = a; l <= b; l++)
      for (int r = r0; r <= r1; r++) {
        w.key[l & 31][r % 28] = bgkey(c, l * 8, r);
        w.vis[l & 31][r % 28] = 1;
      }
    static u8 fro[32][28];
    memset(fro, 0, sizeof fro);
    for (int i = 0; i < 64; i++) {
      const u8 *o = c.oam + i * 4;
      int y = o[0];
      if (y >= 191) continue;
      u32 k;
      if (c.h16) {
        int t = (o[1] & 0xFE) + ((o[1] & 1) ? 256 : 0);
        k = (u32)c.bank[t >> 6] * 64 + (t & 63);
        if (blank(k) && blank(k + 1)) continue;
        k = canp[k];
        k |= 1u << 17;
      } else {
        int t = o[1] + (c.sprhi ? 256 : 0);
        k = (u32)c.bank[t >> 6] * 64 + (t & 63);
        if (blank(k)) continue;
        k |= 3u << 17;
      }
      k |= (o[2] & 3u) << 13 | (o[2] >> 6 & 1u) << 15 | (o[2] >> 7 & 1u) << 16;
      bool beh = o[2] & 0x20;
      w.sp.push_back({o[3], y, k, beh});
      for (int x = 0; x <= 8; x += x == 0 ? 7 : 1)
        for (int q = 0; q < 16; q += q < 8 ? 7 : 8) {
          int px = o[3] + std::min(x, 7), py = y + 1 + q;
          if (px > 255 || py > 191 || (w.m && px < 8)) continue; // the hidden left column shares its tiles with the right edge
          u8 &f = fro[((c.X + px) >> 3) & 31][((c.Y + py) >> 3) % 28];
          if (!f) f = beh ? 2 : 1;
        }
    }
    for (int x = 0; x < 32; x++)
      for (int r = 0; r < 28; r++) w.pri[x][r] = fro[x][r] == 2; // the first sprite over a tile decides, as on the NES
    return w;
  }
  // load what is missing; with a limit, stop when enough has been sent for this picture
  bool load(const Want &w, size_t s0, int lim) {
    for (auto &s : w.sp) {
      if (slot(s.k, false) < 0 && (int)(out.size() - s0) > lim) return false;
      slot(s.k, true);
    }
    for (int r = 0; r < 28; r++)
      for (int c = 0; c < 32; c++)
        if (w.vis[c][r]) {
          if (slot(w.key[c][r], false) < 0 && (int)(out.size() - s0) > lim) return false;
          slot(w.key[c][r], true);
        }
    return true;
  }
  void frame(const Cap3 *c, int left, int lim) {
    size_t s0 = out.size();
    fr++;
    const Cap3 &C = *c;
    Want w = want(C);
    if (!C.on && r1 != 0x82) {
      reg(1, 0x82);
      r1 = 0x82;
    }
    if (C.on) {
      int v = (-C.X) & 255, y = C.Y % 224;
      if (v != r8) {
        reg(8, v);
        r8 = v;
      }
      if (y != r9) {
        reg(9, y);
        r9 = y;
      }
      int q = w.m ? 0x26 : 0x06;
      if (q != r0) {
        reg(0, q);
        r0 = q;
      }
    }
    u8 cr[32];
    memset(cr, 0, 32);
    for (int p = 0; p < 4; p++)
      for (int k = 1; k < 4; k++) {
        cr[1 + p * 3 + k - 1] = smscol(C.pal[p * 4 + k]);
        cr[17 + p * 3 + k - 1] = smscol(C.pal[16 + p * 4 + k]);
      }
    cr[0] = cr[16] = smscol(C.pal[0]);
    for (int i = 0; i < 32;) {
      if (cr[i] == cram[i]) {
        i++;
        continue;
      }
      int j = i;
      while (j < 32 && cr[j] != cram[j]) j++;
      ch(0xC000 | i, cr + i, j - i);
      i = j;
    }
    memcpy(cram, cr, 32);
    if (C.on) {
      load(w, s0, 1 << 30);
      u8 y[65], xn[128];
      int n = 0;
      for (auto &s : w.sp) {
        int k = slot(s.k, false);
        if (k < 0) continue;
        y[n] = s.y;
        xn[n * 2] = s.x;
        xn[n * 2 + 1] = k - 256;
        n++;
      }
      y[n] = 0xD0;
      u8 cur[64][3];
      memset(cur, 0, sizeof cur);
      bool same = n == satn;
      for (int i = 0; i < n; i++) {
        cur[i][0] = y[i];
        cur[i][1] = xn[i * 2];
        cur[i][2] = xn[i * 2 + 1];
        if (memcmp(cur[i], sat[i], 3)) same = false;
      }
      if (!same) {
        if (n) ch(0x7F80, xn, n * 2);
        ch(0x7F00, y, n < 64 ? n + 1 : 64);
        memcpy(sat, cur, sizeof sat);
        satn = n;
      }
      auto val = [&](int x, int r) -> int {
        int k = slot(w.key[x][r], false);
        if (k < 0) k = 0;
        return k | (w.pri[x][r] && k ? 0x1000 : 0);
      };
      for (int r = 0; r < 28; r++)
        for (int x = 0; x < 32;) {
          if (!w.vis[x][r] || val(x, r) == nt[x][r]) {
            x++;
            continue;
          }
          int j = x;
          std::vector<u8> d;
          while (j < 32 && w.vis[j][r] && val(j, r) != nt[j][r]) {
            int q = val(j, r);
            nt[j][r] = q;
            d.push_back(q);
            d.push_back(q >> 8);
            j++;
          }
          ch(0x7800 | (r * 64 + x * 2), d.data(), d.size());
          x = j;
        }
      if (r1 != 0xE2) {
        reg(1, 0xE2);
        r1 = 0xE2;
      }
    }
    std::vector<u8> p;
    for (int i = 0; i < 3; i++)
      if (C.vol[i] && C.tone[i] != psgt[i]) {
        int t = C.tone[i];
        p.push_back(0x80 | i << 5 | (t & 15));
        p.push_back(t >> 4 & 63);
        psgt[i] = t;
      }
    if (C.vol[3] && C.noise != psgn) {
      p.push_back(0xE4 | C.noise);
      psgn = C.noise;
    }
    for (int i = 0; i < 4; i++) {
      int a = C.vol[i] ? (int)std::min(15.0, std::round(-10 * std::log10(C.vol[i] / 15.0))) : 15;
      if (a != psgv[i]) {
        p.push_back(0x90 | i << 5 | a);
        psgv[i] = a;
      }
    }
    if (p.size()) {
      out.push_back(0x40 | p.size());
      out.insert(out.end(), p.begin(), p.end());
    }
    // look ahead: fetch pictures' tiles early, a bit per picture
    for (int i = 1; i <= std::min(left, 24); i++) {
      if (!c[i].on) { continue; }
      Want q = want(c[i]);
      if (!load(q, s0, lim)) break;
    }
    out.push_back(0);
    marks.push_back(out.size());
    maxf = std::max(maxf, (long)(out.size() - s0));
  }
};
