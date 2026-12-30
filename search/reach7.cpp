#include "../core/common.h"
// Plays a hit file, then searches for button presses that put a big bubble at screen position E5,B2 in the frame in which the sound
// engine jumps to EDA0, and tests the result with the loader.
// usage: reach7 sonic.sms hit.txt beam seed loader-test.bin   (environment UP = frames until the pause is lifted)
#include <memory>
#include <cmath>
struct N {
  State s;
  std::vector<u8> in;
  double sc;
};
static const char *LOADER;
int main(int c, char **v) {
  auto rom = loadf(v[1]);
  LOADER = v[5];
  int LEV = 9;
  static SMS e, q;
  e.init(rom.data(), rom.size());
  q.init(rom.data(), rom.size());
  size_t B = atoi(v[3]);
  int x0 = 0, x1 = 0;
  auto rd = [&](const State &s, int a) { return s.ram[a & 0x1fff] | s.ram[(a + 1) & 0x1fff] << 8; };
  (void)x0;
  (void)x1;
  (void)LEV;
  {
    FILE *h = fopen(v[2], "r");
    char ln[200];
    int lev = 9, off = 0;
    std::vector<std::pair<u8, u8>> l;
    while (fgets(ln, 200, h)) {
      unsigned p, z;
      if (sscanf(ln, "# level %x %x", &lev, &off) == 2) continue;
      if (sscanf(ln, "%x %u", &p, &z) == 2) l.push_back({(u8)p, (u8)z});
    }
    fclose(h);
    bool in = false, hit = false;
    for (size_t i = 0; i < l.size() + 3 && !hit; i++) {
      e.s.pdc = i < l.size() ? l[i].first : 0xff;
      e.s.pause = i < l.size() ? l[i].second : 0;
      u32 fr = e.s.frame;
      while (e.s.frame == fr && !hit) {
        if (e.s.pc == 0x1CED && !in) {
          R(e, 0xD23E) = lev;
          R(e, 0xD223) = off;
          in = true;
        }
        if (e.s.pc == 0x91EB && e.s.bank[2] == 15) hit = true;
        e.step();
      }
    }
    if (!hit) {
      puts("no hit");
      return 1;
    }
    bool pz = false;
    for (size_t i = l.size() > 4 ? l.size() - 4 : 0; i < l.size(); i++) pz |= l[i].second;
    {
      u32 fr = e.s.frame;
      while (e.s.frame == fr) e.step();
    }
    e.s.pdc = 0xff;
    u32 f1 = e.s.frame, ff = f1;
    e.s.pause = 0;
    int UP = getenv("UP") ? atoi(getenv("UP")) : 4;
    while (e.s.frame < f1 + (pz ? UP + 3 : 1)) {
      if (e.s.frame != ff) {
        ff = e.s.frame;
        e.s.pause = pz && ((int)(ff - f1) == UP || (int)(ff - f1) == UP + 1);
      }
      e.step();
    }
    printf("pause %d\n", pz);
  }
  printf("start f%u x %04X y %04X mus %04X\n", e.s.frame, rd(e.s, 0xD3FE), rd(e.s, 0xD401), rd(e.s, 0xDC20));
  fflush(stdout);
  q.s = e.s;
  q.s.pdc = 0xff;
  u32 f0 = q.s.frame;
  while (q.s.pc != 0xEDA0 && q.s.frame < f0 + 1300) q.step();
  int T = q.s.frame - f0;
  printf("EDA0 after %d frames\n", T);
  fflush(stdout);
  if (T >= 1300) return 0;
  std::vector<std::unique_ptr<N>> b;
  b.emplace_back(new N{e.s, {}, 0});
  static const u8 mv[] = {0xff, 0xff & ~8, 0xff & ~4, 0xff & ~0x10, 0xff & ~0x18, 0xff & ~0x14};
  Rng g{(u64)atoi(v[4])};
  std::map<int, int> nx9;
  int won = 0, tested = 0;
  std::map<int, int> seen;
  double bestd = 1e9;
  for (int t = 0; t < T + 2;) {
    int ST = t < T - 40 ? 4 : 2;
    std::map<u64, std::unique_ptr<N>> nx;
    for (auto &n : b)
      for (u8 m : mv) {
        q.s = n->s;
        u32 f1 = q.s.frame;
        q.s.pdc = m;
        bool bad = false;
        u32 gd = 0, lf = f1;
        bool done = false;
        while (q.s.frame < f1 + ST) {
          if (q.s.frame != lf) {
            lf = q.s.frame;
            gd = 0;
          }
          if (q.s.pc == 0xEDA0 && q.s.lastpc == 0x450A) {
            done = true;
            break;
          }
          if (++gd > 200000 || q.s.pc == 0x28B) {
            bad = true;
            break;
          }
          q.step();
        }
        if (bad) continue;
        int cx = rd(q.s, 0xD25A), cy = rd(q.s, 0xD25D);
        int sx = R(q, 0xD000), sy = R(q, 0xD001);
        if (done) {
          tested++;
          seen[sx << 8 | sy]++;
          double d = 1e9;
          for (int i = 0; i < 60; i++) {
            int a = R(q, 0xD000 + 3 * i), b2 = R(q, 0xD001 + 3 * i), a2 = R(q, 0xD003 + 3 * i);
            if (a2 == a + 8 && R(q, 0xD004 + 3 * i) == b2) d = std::min(d, (double)abs(a - 0xE5) + abs(b2 - 0xB2));
          }
          if (d < bestd) {
            bestd = d;
            printf("run at +%d x0 %02X yw %02X cam %04X %04X\n", q.s.frame - f0, sx, sy, cx, cy);
            fflush(stdout);
          }
          static auto PL = loadf(LOADER);
          static bool pi = false;
          if (!pi) {
            pi = true;
            PL.resize(1 << 18, 0xff);
          }
          static State s9;
          s9 = q.s;
          q.stream = PL.data();
          q.spos = 0;
          int k = 0;
          while (++k < 40000) {
            if (R(q, 0xC800) == 0xDE && R(q, 0xC801) == 0xAD && R(q, 0xC802) == 0xBE) {
              won++;
              printf("*** LOADER RAN: next %02X %02X at +%d, %u bytes read; inputs", s9.ram[0x1006], s9.ram[0x1007],
                     q.s.frame - f0, q.spos);
              for (u8 z : n->in) printf(" %02X", z);
              printf(" %02X\n", m);
              fflush(stdout);
              break;
            }
            if (q.s.pc == 0xCE || q.s.pc < 8 || q.s.pc == 0x28B) break;
            q.step();
          }
          if (k >= 0 && sx == 0xE5 && sy == 0xB2 && q.spos > 200) nx9[s9.ram[0x1006] << 8 | s9.ram[0x1007]]++;
          q.stream = nullptr;
          continue;
        }
        int x = rd(q.s, 0xD3FE), y = rd(q.s, 0xD401), vy = (int16_t)rd(q.s, 0xD406);
        if (y > 0x3A0 || y < 0x20) continue;
        double lead = T - t - ST;
        double sc = 1e9;
        for (int i = 1; i < 32; i++) {
          int m2 = 0xD3FC + 26 * i;
          if (R(q, m2) != 0x20) continue;
          int bx = rd(q.s, m2 + 2), by = rd(q.s, m2 + 5);
          double fx = bx, fy = by - 0.406 * lead;
          double tx = fx - 0xE5, ty = fy - 0xB2;
          double d = fabs(tx - cx) + fabs(ty - cy);
          if (cx > tx) d += 0.6 * std::max(0.0, x - (tx + 0x60));
          else if (cx < tx) d += 0.6 * std::max(0.0, (tx + 0x88) - x);
          if (cy > ty + 1) d += 0.5 * std::max(0.0, y - (ty + 0x50));
          else if (cy < ty - 1) d += 0.5 * std::max(0.0, (ty + 0x78) - y);
          sc = std::min(sc, d);
        }
        if (sc > 1e8) sc = 500;
        sc += (double)g.r(100) / 100;
        u64 kk =
            (u64)(x >> 2) << 40 | (u64)(y >> 2) << 20 | (u64)((vy + 4096) >> 7) << 4 | (R(q, 0xD414) >> 7) << 1 | (m >> 4 & 1);
        if (lead < 70) {
          int vx = (int16_t)rd(q.s, 0xD403);
          kk = (u64)cx << 44 | (u64)cy << 28 | (u64)((vx + 4096) >> 6) << 16 | (u64)((vy + 4096) >> 6) << 4 | (m >> 4 & 1);
        }
        auto &z = nx[kk];
        if (!z || z->sc > sc) {
          auto nn = n->in;
          nn.push_back(m);
          z.reset(new N{q.s, nn, sc});
        }
      }
    std::vector<std::unique_ptr<N>> all;
    for (auto &[k, z] : nx) all.push_back(std::move(z));
    std::sort(all.begin(), all.end(), [](auto &a, auto &b) { return a->sc < b->sc; });
    std::map<int, int> col;
    b.clear();
    for (auto &z : all) {
      int xx = rd(z->s, 0xD3FE) >> 3;
      if (col[xx]++ >= (int)B / 10) continue;
      b.push_back(std::move(z));
      if (b.size() >= B) break;
    }
    if (b.empty()) break;
    t += ST;
  }
  printf("tested %d endings, our code ran %d; pairs", tested, won);
  int i = 0;
  (void)i;
  printf(" INIR next:");
  for (auto &[a, k] : nx9) printf(" %04X:%d", a, k);
  puts("");
}
