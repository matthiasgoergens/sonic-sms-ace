// the curtain comes down over the frozen Sonic picture, then hands over to the SMB3 pictures without a visible change
#pragma once
#include "pictures.h"
#include "../core/common.h"
typedef std::string Pat;
struct Intro {
  State s;
  const u8 *pic;
  std::vector<u8> &o;
  std::vector<size_t> &marks;
  u8 S[32][28][8][8];
  int X0[32], Y0[28];
  u16 nt[32][28];
  std::vector<std::vector<u8>> ref;
  u8 base[256 * 192];
  int vol[4] = {15, 15, 15, 15};
  Pat vr[512];
  long used[512];
  bool ok[512];
  std::map<Pat, int> idx;
  long fr = 0;
  long maxf = 0;
  size_t s0 = 0;
  int distinct = 0;
  struct Sp {
    int x, y, slot;
    u8 pat[64];
  };
  std::vector<Sp> sp;
  void ch(u16 a, const u8 *d, int n) {
    while (n >= 16) {
      int q = std::min(n / 8, 63);
      o.push_back(0xC0 | q);
      o.push_back(a & 255);
      o.push_back(a >> 8);
      o.insert(o.end(), d, d + q * 8);
      d += q * 8;
      n -= q * 8;
      a += q * 8;
    }
    if (n > 0) {
      o.push_back(n);
      o.push_back(a & 255);
      o.push_back(a >> 8);
      o.insert(o.end(), d, d + n);
    }
  }
  void reg(int r, int v) {
    o.push_back(0x81);
    o.push_back(v);
    o.push_back(0x80 | r);
  }
  Pat pack(const u8 p[8][8]) {
    Pat t(32, 0);
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 8; x++)
        for (int b = 0; b < 4; b++) t[y * 4 + b] |= (p[y][x] >> b & 1) << (7 - x);
    return t;
  }
  int cur(int x, int y, int b) { return pic[(y + 192 - b) * 256 + x] == 0x16 ? 10 : 11; }
  Pat cell(int c, int r, int b) {
    u8 p[8][8];
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 8; x++) {
        int X = (X0[c] + x) & 255, Y = Y0[r] + y;
        p[y][x] = Y >= 192 ? 11
                  : Y < b
                      ? (Y + 192 - b < 0 || Y < 0 ? (pic[(((Y + 192 - b) & 7) + 8) * 256 + X] == 0x16 ? 10 : 11) : cur(X, Y, b))
                      : S[c][r][y][x];
      }
    return pack(p);
  }
  Pat inner(int c, int r, int b) {
    u8 p[8][8];
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 8; x++) {
        int X = (X0[c] + x) & 255, Y = ((Y0[r] + y + 192 - b) & 7) + 8;
        p[y][x] = pic[Y * 256 + X] == 0x16 ? 10 : 11;
      }
    return pack(p);
  }
  bool vis(int r) { return Y0[r] > -8 && Y0[r] < 192; }
  int par(int c) { return (X0[c] >> 3) & 1; }
  // tiles for the picture with the curtain's edge at b; b=0: only the black strip on the left
  std::vector<std::pair<int, Pat>> need(int b) {
    std::vector<std::pair<int, Pat>> v;
    for (int r = 0; r < 28; r++)
      if (vis(r) && (Y0[r] < b || b == 0))
        for (int c = 0; c < 32; c++) {
          if (b == 0 && !(X0[c] < 8 || X0[c] > 248)) continue;
          Pat p = cell(c, r, b);
          if (b && p == inner(c, r, b)) continue;
          v.push_back({r * 32 + c, p});
        }
    return v;
  }
  int find(const Pat &p, bool load, int lo = 0, int hi = 384) {
    auto it = idx.find(p);
    if (it != idx.end() && it->second >= lo && it->second < hi) {
      used[it->second] = std::max(used[it->second], fr);
      return it->second;
    }
    if (!load) {
      printf("tile missing at %ld\n", fr);
      exit(1);
    }
    int b = -1;
    for (int i = lo; i < hi; i++)
      if (ok[i] && used[i] < fr - 1 && (b < 0 || used[i] < used[b])) b = i;
    if (b < 0) {
      int nn = 0;
      for (int i = lo; i < hi; i++) nn += ok[i];
      printf("no free tile: picture %ld, range %d-%d, allowed %d\n", fr, lo, hi, nn);
      exit(1);
    }
    if (vr[b].size()) {
      auto j = idx.find(vr[b]);
      if (j != idx.end() && j->second == b) idx.erase(j);
    }
    vr[b] = p;
    idx[p] = b;
    used[b] = fr;
    ch(0x4000 | b * 32, (const u8 *)p.data(), 32);
    distinct++;
    return b;
  }
  void name(int c, int r, u16 v) { nt[c][r] = v; }
  void flush(const u16 old[32][28], int base = 0x7800) {
    for (int q = 0; q < 28; q++)
      for (int x = 0; x < 32;) {
        if (nt[x][q] == old[x][q]) {
          x++;
          continue;
        }
        std::vector<u8> d;
        int j = x;
        while (j < 32 && nt[j][q] != old[j][q]) {
          d.push_back(nt[j][q]);
          d.push_back(nt[j][q] >> 8);
          j++;
        }
        ch(base | (q * 64 + x * 2), d.data(), d.size());
        x = j;
      }
  }
  void end(const std::vector<u8> &im) {
    if (fr % 5 == 4) {
      std::vector<u8> p;
      for (int i = 0; i < 4; i++)
        if (vol[i] < 15) p.push_back(0x90 | i << 5 | ++vol[i]);
      if (p.size()) {
        o.push_back(0x40 | p.size());
        o.insert(o.end(), p.begin(), p.end());
      }
    } // Sonic's last note fades out
    o.push_back(0);
    marks.push_back(o.size());
    maxf = std::max(maxf, (long)(o.size() - s0));
    s0 = o.size();
    fr++;
    ref.push_back(im);
  }
  std::vector<u8> shot(int b) {
    std::vector<u8> v(base, base + 256 * 192);
    for (int y = 0; y < b; y++)
      for (int x = 0; x < 256; x++) v[y * 256 + x] = cur(x, y, b) == 10 ? smscol(0x16) : 0;
    return v;
  }
  Intro(const State &st, const u8 *p, std::vector<u8> &out, std::vector<size_t> &mk, const u8 *rgb)
      : s(st), pic(p), o(out), marks(mk) {
    s0 = o.size();
    for (int i = 0; i < 256 * 192; i++) {
      auto q = [&](int k) { return rgb[i * 3 + k] / 85; };
      base[i] = q(0) | q(1) << 2 | q(2) << 4;
    }
    int hs = s.vreg[8], vs = s.vreg[9] % 224;
    for (int c = 0; c < 32; c++) X0[c] = (c * 8 + hs) & 255;
    for (int r = 0; r < 28; r++) {
      Y0[r] = ((r * 8 - vs) % 224 + 224) % 224;
      if (Y0[r] >= 217) Y0[r] -= 224;
    }
    for (int i = 0; i < 512; i++) {
      used[i] = -9;
      ok[i] = i < 440;
    }
    int w = 0;
    for (int c = 0; c < 32; c++)
      for (int r = 0; r < 28; r++) {
        u16 q = s.vram[0x3800 + r * 64 + c * 2] | s.vram[0x3801 + r * 64 + c * 2] << 8;
        nt[c][r] = q;
        if (vis(r)) {
          ok[q & 511] = false;
          if (q & 0x800) w++;
        }
        for (int y = 0; y < 8; y++)
          for (int x = 0; x < 8; x++) {
            int ty = (q & 0x400) ? 7 - y : y, tx = (q & 0x200) ? x : 7 - x, k = 0;
            for (int b = 0; b < 4; b++) k |= (s.vram[(q & 511) * 32 + ty * 4 + b] >> tx & 1) << b;
            if (vis(r) && (k == 10 || k == 11)) w++;
            if ((s.vreg[0] & 0x20) && ((X0[c] + x) & 255) < 8) k = 11;
            S[c][r][y][x] = k;
          }
      }
    if (w) printf("warning: scene uses the curtain's colours or the other palette: %d\n", w);
    for (int i = 0; i < 64; i++) {
      int y = s.vram[0x3F00 + i];
      if (y == 0xD0) break;
      if (y >= 191 && y < 240) continue;
      Sp q;
      q.x = s.vram[0x3F80 + i * 2];
      int t = s.vram[0x3F81 + i * 2] & ~1;
      q.y = y >= 240 ? y - 256 : y;
      memcpy(q.pat, s.vram + 0x2000 + t * 32, 64);
      ok[256 + t] = ok[257 + t] = false;
      sp.push_back(q);
    }
    int n = 256;
    for (auto &q : sp) {
      while (!(n < 440 && ok[n] && ok[n + 1])) n += 2;
      q.slot = n;
      n += 2;
    }
    int top = n;
    for (int i = 256; i < 512; i++) ok[i] = false;
    printf("sprites %zu, own tiles up to %d\n", sp.size(), top);
  }
  void repair(const State &n) {
    std::set<int> t;
    for (int c = 0; c < 32; c++)
      for (int r = 0; r < 28; r++)
        if (vis(r)) {
          int k = nt[c][r] & 511;
          if (memcmp(n.vram + k * 32, s.vram + k * 32, 32)) t.insert(k);
        }
    for (int k : t) ch(0x4000 | k * 32, s.vram + k * 32, 32);
    printf("picture tiles put back: %zu\n", t.size());
  }
  void run(int hold, int lim) { // black and red, own sprite tiles, black strip as tiles
    for (auto &q : sp) {
      ch(0x4000 | q.slot * 32, q.pat, 64);
      if (o.size() - s0 > 800) end(shot(0));
    }
    for (auto &k : need(0)) ok[find(k.second, true)] = false;
    u8 cr[2] = {smscol(0x16), 0};
    ch(0xC00A, cr, 2);
    end(shot(0));
    end(shot(0));
    {
      u16 old[32][28];
      memcpy(old, nt, sizeof nt);
      for (auto &k : need(0)) {
        int c = k.first & 31, r = k.first >> 5;
        name(c, r, find(k.second, false) | (nt[c][r] & 0x1000));
      }
      flush(old);
      reg(0, s.vreg[0] & ~0x20);
      std::vector<u8> d;
      for (auto &q : sp) {
        d.push_back(q.x);
        d.push_back(q.slot - 256);
      }
      ch(0x7F80, d.data(), d.size());
      d.clear();
      for (auto &q : sp) d.push_back(q.y);
      d.push_back(0xD0);
      ch(0x7F00, d.data(), d.size());
    }
    for (int h = 0; h < hold; h++) {
      ahead(2, lim);
      end(shot(0));
    }
    for (int b = 2; b <= 192; b += 2) {
      u16 old[32][28];
      memcpy(old, nt, sizeof nt);
      Pat in[2];
      for (int c = 0; c < 2; c++)
        for (int r = 0; r < 28; r++)
          if (vis(r) && Y0[r] + 8 <= b - 8) in[par(c)] = inner(c, r, b);
      if (in[0].empty())
        for (int c = 0; c < 2; c++) in[par(c)] = inner(c, 0, b);
      ch(0x4000 | 440 * 32, (const u8 *)(in[0] + in[1]).data(), 64);
      std::map<int, Pat> nd;
      for (auto &k : need(b)) nd[k.first] = k.second;
      for (int r = 0; r < 28; r++)
        if (vis(r) && Y0[r] < b)
          for (int c = 0; c < 32; c++) {
            auto it = nd.find(r * 32 + c);
            if (it == nd.end()) name(c, r, 440 + par(c));
            else {
              int k = b == 192 ? find(it->second + "F", false, 442, 448) : find(it->second, false);
              name(c, r, k | (Y0[r] + 8 > b ? nt[c][r] & 0x1000 : 0));
            }
          }
      flush(old);
      u8 z[8] = {0};
      for (auto &q : sp)
        for (int l = 0; l < 16; l += 1) {
          int Y = q.y + 1 + l;
          if (Y >= b - 2 && Y < b) {
            int n = l + 1 < 16 && Y + 1 < b ? 2 : 1;
            ch(0x4000 | (q.slot * 32 + l * 4), z, n * 4);
            l += n - 1;
          }
        }
      if (b < 192) ahead(b + 2, lim);
      end(shot(b));
    }
    // closed: same picture from a second name table, so the first is free for SMB3
    u8 d0 = 0xD0;
    ch(0x7F00, &d0, 1);
    end(shot(192));
    {
      for (int r = 0; r < 28; r++) {
        u8 d[64];
        for (int c = 0; c < 32; c++) {
          d[c * 2] = nt[c][r];
          d[c * 2 + 1] = nt[c][r] >> 8;
        }
        ch(0x7000 | r * 64, d, 64);
        if (o.size() - s0 > 900) end(shot(192));
      }
    }
    end(shot(192));
    reg(2, 0xFD);
    end(shot(192));
    printf("curtain: %zu pictures, %d tiles sent, most bytes in one picture %ld\n", ref.size(), distinct, maxf);
  }
  void ahead(int b, int lim) {
    for (int i = 0; b <= 192 && i < 12; i++, b += 2) {
      for (auto &k : need(b)) {
        bool have = idx.count(b == 192 ? k.second + "F" : k.second);
        if (!have && i > 0 && (int)(o.size() - s0) > lim) return;
        long f = fr;
        fr += 1 + i;
        long keep = fr;
        // a slot shown now or needed later must stay
        fr = f;
        int q = b == 192 ? find(k.second + "F", true, 442, 448) : find(k.second, true);
        used[q] = std::max(used[q], keep);
        if (b == 192) ok[q] = false;
      }
      if (b == 190)
        for (int i = 442; i < 448; i++) ok[i] = true;
    }
  }
};
inline void prep(Conv3 &k, const Cap3 *c, int n, int lim) {
  k.r1 = 0xE2;
  for (int i = 384; i < 448; i++) {
    k.sl[i].key = 0x7fff0000u | i;
    k.sl[i].used = 1L << 60;
  }
  k.sl[0].key = 0x80000;
  k.sl[0].used = 1L << 60;
  k.idx[0x80000] = 0;
  u8 e[32] = {0};
  k.ch(0x4000, e, 32);
  auto w = k.want(c[0]);
  size_t s0 = k.out.size();
  auto brk = [&] {
    if ((int)(k.out.size() - s0) > lim) {
      k.out.push_back(0);
      k.marks.push_back(k.out.size());
      s0 = k.out.size();
    }
  };
  for (int r = 0; r < 28; r++)
    for (int x = 0; x < 32; x++)
      if (w.vis[x][r]) {
        k.slot(w.key[x][r], true);
        brk();
      }
  for (int r = 0; r < 28; r++) {
    std::vector<u8> d;
    for (int x = 0; x < 32; x++) {
      int q = 0;
      if (w.vis[x][r]) {
        q = k.slot(w.key[x][r], false);
        if (w.pri[x][r] && q) q |= 0x1000;
      }
      k.nt[x][r] = q;
      d.push_back(q);
      d.push_back(q >> 8);
    }
    k.ch(0x7800 | r * 64, d.data(), 64);
    brk();
  }
  k.out.push_back(0);
  k.marks.push_back(k.out.size());
  k.reg(2, 0xFF);
  for (int i = 384; i < 448; i++) {
    k.sl[i].key = ~0u;
    k.sl[i].used = k.fr + 1;
  }
}
