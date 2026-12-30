#include "../core/common.h"
#include <ctime>
#include <cmath>
// Starts some frames before a known hit and looks for more hits near it: the frame interrupt has to land between the two bank writes at
// 4A20 and 4A23 in a loop whose counter D223 is 0, with Sonic at a useful height and rising. The counter's value at level start stands
// for how long the earlier levels took, so it is taken from the hit file.
// usage: HITF=hit.txt KM=frames-before near6 sonic.sms 9 seed seconds out-prefix 5000 27C 29A FFFF 33A 377
struct Fr {
  u8 pad, pause;
};
static vector<u8> rom;
static const int HIT = 59736, SN = 0xB8, LEN = 640;
static u64 vb0, irqin, irqsum;
static int LEV;
static vector<int> YS;
static int MU = 0x7921;
static bool targets(SMS &e) {
  if (MU == 0xFFFF) return true;
  int m = R(e, 0xDC20) | R(e, 0xDC21) << 8;
  return m >= 0x7901 && m <= MU;
}
static int X0 = 0, X1 = 0xffff;
static inline int xdist(int x) { return x < X0 ? X0 - x : x > X1 ? x - X1 : 0; }
static inline int XX(SMS &e) { return R(e, 0xD3FE) | R(e, 0xD3FF) << 8; }
static int ydist(int y) {
  int b = 9999;
  for (int p : YS) b = std::min(b, abs(y - p));
  return b;
}
struct Obs {
  bool hit = false, ram = false;
  u16 from = 0, to = 0, hl = 0, x = 0, y = 0;
  long P = -1;
  int Pfc = -1, Py = 0;
  bool wet = false, up = false;
  int mu = 0;
};
static inline int Y(SMS &e) { return R(e, 0xD401) | R(e, 0xD402) << 8; }
static long gsince = 0, gs4 = 0;
static int vyc(const SMS &h) {
  int v = (int)(int16_t)(h.s.ram[0x1406] | h.s.ram[0x1407] << 8);
  return std::max(0, v + 0x130) + std::max(0, -0x188 - v);
}
static int yd(int y, bool up, int mu) {
  int a = abs(y - 0x33A) + (up ? 0 : 6);
  if (mu >= 0x7901 && mu <= 0x7925) a = std::min(a, abs(y - 0x377));
  return a;
}
static inline void frame(SMS &e, Fr f, Obs &o) {
  e.s.pdc = f.pad;
  e.s.pause = f.pause;
  u32 fr = e.s.frame;
  while (e.s.frame == fr) {
    u16 pc = e.s.pc;
    if (pc == 0x1DB5) {
      long since = (e.s.line >= 192 ? (e.s.line - 192) : (e.s.line + 70)) * 228 + (long)e.s.linecyc - VOFF;
      vb0 = e.s.cyc - since;
      gsince = since;
      irqsum = 0;
      irqin = 0;
    } else if (pc == 0x38) irqin = e.s.cyc;
    else if (pc == 0xF1 && irqin) {
      irqsum += e.s.cyc - irqin + 10;
      irqin = 0;
    } else if (pc == 0x4A23) {
      gs4 = gsince;
      o.P = (long)(e.s.cyc - vb0 - irqsum);
      o.Pfc = R(e, 0xD223);
      o.Py = Y(e);
      o.mu = R(e, 0xDC20) | R(e, 0xDC21) << 8;
      o.wet = (R(e, 0xD414) & 0x10) && (R(e, 0xD206) & 0x80) && !(R(e, 0xD205) & 1);
    } else if (pc == 0x522D) o.up = e.s.bc.b.l == 0xF0;
    else if (pc == 0x91EB && e.s.bank[2] == 15 && !o.hit) {
      o.hit = true;
      o.hl = e.s.hl.w;
      o.x = R(e, 0xD3FE) | R(e, 0xD3FF) << 8;
      o.y = Y(e);
    } else if (pc == 0x31C && e.s.lastpc == 0x320 && !(R(e, 0xD200) & 1) && !e.s.nmi_pend && !e.intline()) {
      int k = ((e.s.linecyc < VOFF ? VOFF - 1 : 227) - (int)e.s.linecyc) / 32;
      if (k > 0) {
        e.s.linecyc += 32 * k;
        e.s.cyc += 32 * k;
      }
    }
    e.step();
    if (e.s.pc >= 0xC000) {
      o.ram = true;
      o.from = e.s.lastpc;
      o.to = e.s.pc;
      return;
    }
  }
}
static long evalu(const SMS &st, const vector<Fr> &l, Obs &o, int &used, SMS &q) {
  q = st;
  irqsum = irqin = 0;
  o = Obs();
  used = 0;
  for (auto &f : l) {
    frame(q, f, o);
    used++;
    if (o.hit) return 30 * yd(o.y, o.up, o.mu) + vyc(q) + 20 * xdist(o.x);
    if (o.ram) return 1 << 29;
    if (o.Pfc == 0)
      return labs(o.P - HIT - 6) + (o.wet ? 0 : 20000) + 4 * std::max(0, XX(q) - X1) + vyc(q) + 30 * yd(o.Py, o.up, o.mu) +
             20 * xdist(XX(q));
  }
  return 1 << 28;
}
struct Ck {
  State s;
  u64 a, b, c;
};
static const int CS = 4;
static vector<Ck> CA(LEN / CS + 2), CB(LEN / CS + 2);
static int cused = 0;
// evaluate l, which differs from the current list only from frame a on; checkpoints of the current list in CA, new ones go to CB
static long evalc(const vector<Fr> &l, int a, Obs &o, int &used, SMS &q) {
  int k = std::min(a, std::max(cused - 1, 0)) / CS;
  q.s = CA[k].s;
  vb0 = CA[k].a;
  irqin = CA[k].b;
  irqsum = CA[k].c;
  o = Obs();
  used = k * CS;
  for (int i = k * CS; i < LEN; i++) {
    if (i % CS == 0) {
      auto &z = CB[i / CS];
      z.s = q.s;
      z.a = vb0;
      z.b = irqin;
      z.c = irqsum;
    }
    o.P = -1;
    o.Pfc = -1;
    frame(q, l[i], o);
    used++;
    if (o.hit) return 30 * yd(o.y, o.up, o.mu) + vyc(q) + 20 * xdist(o.x);
    if (o.ram) return 1 << 29;
    if (o.Pfc == 0)
      return labs(o.P - HIT - 6) + (o.wet ? 0 : 20000) + 4 * std::max(0, XX(q) - X1) + vyc(q) + 30 * yd(o.Py, o.up, o.mu) +
             20 * xdist(XX(q));
  }
  return 1 << 28;
}
static void take(int a, int used) {
  int k = std::min(a, std::max(cused - 1, 0)) / CS;
  for (int i = k; i * CS < used; i++) std::swap(CA[i], CB[i]);
  cused = used;
}
[[maybe_unused]] static int mism(const SMS &h, int dl, int &mx, int &my) {
  auto rd = [&](int a) { return h.s.ram[a & 0x1fff] | h.s.ram[(a + 1) & 0x1fff] << 8; };
  int cx = rd(0xD25A), cy = rd(0xD25D), best = 9999;
  for (int i = 1; i < 32; i++) {
    int m = 0xD3FC + 26 * i;
    if (h.s.ram[m & 0x1fff] != 0x20) continue;
    int ex = rd(m + 2) - 0xE5 - cx, ey = rd(m + 5) - (int)(0.21 * dl) - 0xB2 - cy;
    int d = std::max(0, abs(ex) - 6) * 3 + std::max(0, abs(ey) - 20);
    if (d < best) {
      best = d;
      mx = ex;
      my = ey;
    }
  }
  return best;
}
static SMS ckm;
static int delay(const SMS &h, int &C, bool pz) {
  ckm = h;
  ckm.s.pdc = 0xff;
  ckm.s.pause = 0;
  u32 f0 = ckm.s.frame, f = f0;
  long g = 0;
  C = 0;
  int D = -1, qz = 0;
  while (ckm.s.frame < f0 + 800) {
    if (ckm.s.frame != f) {
      f = ckm.s.frame;
      g = 0;
      ckm.s.pause = pz && (f - f0 == 4 || f - f0 == 5);
      int d = R(ckm, 0xD223);
      if (d == D) {
        if (++qz > 60) return -1;
      } else qz = 0, D = d;
    }
    if (++g > 200000 || ckm.s.pc == 0x28B) return -1;
    if (ckm.s.lastpc == 0x450A && ckm.s.pc >= 0xC000) {
      if (ckm.s.pc == 0xEDA0) {
        C = ckm.s.bc.w & 255;
        return ckm.s.frame - f0;
      }
      return -2;
    }
    ckm.step();
  }
  return 0;
}
static SMS start;
static vector<Fr> boot;
static double T() { return clock() / (double)CLOCKS_PER_SEC; }
int main(int c, char **v) {
  rom = loadf(v[1]);
  LEV = strtol(v[2], 0, 16);
  u64 seed = strtoull(v[3], 0, 10);
  double lim = atof(v[4]);
  const char *out = v[5];
  long thr = atol(v[6]);
  X0 = strtol(v[7], 0, 16);
  X1 = strtol(v[8], 0, 16);
  MU = strtol(v[9], 0, 16);
  for (int i = 10; i < c; i++) YS.push_back(strtol(v[i], 0, 16));
  static SMS e, q, snap;
  Obs o;
  start.init(rom.data(), rom.size());
  bool in = false;
  while (!in) {
    Fr f{(u8)((start.s.frame / 20 & 1) ? 0xef : 0xff), 0};
    boot.push_back(f);
    start.s.pdc = f.pad;
    u32 fr = start.s.frame;
    while (start.s.frame == fr) {
      if (start.s.pc == 0x1CED && !in) {
        R(start, 0xD23E) = LEV;
        in = true;
      }
      start.step();
    }
  }
  u64 cand = 0, ok = 0, evals = 0, hits = 0, rams = 0, zeros = 0, runs = 0, arr = 0;
  static u64 ph[12];
  u64 grown = 0;
  struct G {
    Ck k;
    vector<Fr> l;
    double w;
  };
  {
    vector<Fr> fl;
    int L9 = 9;
    unsigned offu = 0;
    FILE *h = fopen(getenv("HITF"), "r");
    char ln[200];
    while (fgets(ln, 200, h)) {
      unsigned p, z;
      if (sscanf(ln, "# level %x %x", &L9, &offu) == 2) continue;
      if (sscanf(ln, "%x %u", &p, &z) == 2) fl.push_back(Fr{(u8)p, (u8)z});
    }
    fclose(h);
    u8 off = offu;
    fl.erase(fl.begin(), fl.begin() + boot.size());
    vector<Fr> log;
    Rng g{seed * 999983 + 77};
    u64 sd = seed;
    (void)sd;
    (void)runs;
    (void)arr;
    (void)zeros;
    (void)ph;
    (void)thr;
    (void)grown;
    static vector<G> pop;
    int N = fl.size();
    int KM = atoi(getenv("KM"));
    e = start;
    R(e, 0xD223) = off;
    Obs o0;
    for (int i = 0; i < N - KM; i++) frame(e, fl[i], o0);
    log.assign(fl.begin(), fl.begin() + N - KM);
    u64 e0 = vb0, e1 = irqin, e2 = irqsum;
    q = e;
    {
      G z;
      z.k.s = e.s;
      z.k.a = e0;
      z.k.b = e1;
      z.k.c = e2;
      z.w = HIT;
      pop.push_back(z);
      for (int i = N - KM; i < N - KM + 100; i++) {
        frame(q, fl[i], o0);
        if ((N - i) % 30 == 0) {
          G y;
          y.k.s = q.s;
          y.k.a = vb0;
          y.k.b = irqin;
          y.k.c = irqsum;
          y.w = HIT;
          y.l.assign(fl.begin() + N - KM, fl.begin() + i + 1);
          pop.push_back(y);
        }
      }
    }
    printf("start %zu states, D223 %02X\n", pop.size(), R(e, 0xD223));
    auto restore = [&] {
      vb0 = e0;
      irqin = e1;
      irqsum = e2;
    };
    while (T() < lim) {
      cand++;
      // final loops: rollouts to F6, fan out to the zero loop, exhaustive last three frames for near misses
      struct C2 {
        Ck k;
        vector<Fr> l;
        long pm;
      };
      auto load = [&](const Ck &k) {
        q.s = k.s;
        vb0 = k.a;
        irqin = k.b;
        irqsum = k.c;
      };
      auto save = [&](Ck &k) {
        k.s = q.s;
        k.a = vb0;
        k.b = irqin;
        k.c = irqsum;
      };
      double tg = T();
      long bestS = 1 << 30, bestP = 1 << 30;
      int near = 0;
      long ns = 0;
      bool won = false;
      long trials = 0;
      struct St {
        vector<Fr> l;
        const G *g;
        long s;
        int tries;
      };
      std::map<int, St> bins;
      double budget = 4;
      vector<Fr> bL;
      const G *bG = nullptr;
      long bV = 1 << 30;
      static const u8 MV[] = {0xff, 0xf7, 0xfb, 0xef, 0xe7, 0xeb, 0xfd};
      while (T() - tg < budget && !won) {
        const G &g0 = pop[g.r(pop.size())];
        load(g0.k);
        C2 z;
        z.l = g0.l;
        int h2 = 0;
        u8 p2 = 0xff;
        int x2 = X0 + g.r(X1 - X0 + 1);
        int jp = g.r(2) ? 3 : 9;
        Obs ob;
        long pl = 0;
        bool bad = false;
        int n = 0;
        auto roll = [&](int until, vector<Fr> &l, int maxn) -> int {
          for (int i = 0; i < maxn; i++) {
            if (h2-- <= 0) {
              h2 = g.r(7);
              p2 = 0xff;
              int d = XX(q) - x2;
              if (d > 1 && g.r(6)) p2 &= ~4;
              else if (d < -1 && g.r(6)) p2 &= ~8;
              if (g.r(jp) == 0) p2 &= ~0x10;
            }
            Fr f{p2, 0};
            l.push_back(f);
            ob.P = -1;
            ob.Pfc = -1;
            frame(q, f, ob);
            if (ob.hit) return 2;
            if (ob.ram) return -1;
            if (ob.P > 0) pl = std::max(pl, ob.P);
            if (ob.Pfc == until) return 1;
          }
          return -1;
        };
        if (roll(0xF4, z.l, LEN) != 1) continue;
        (void)n;
        (void)bad;
        trials++;
        if (ydist(Y(q)) > 0x30) continue;
        save(z.k);
        for (int r = 0; r < 14 && !won; r++) {
          load(z.k);
          h2 = 0;
          vector<Fr> l = z.l;
          x2 = X0 + g.r(X1 - X0 + 1);
          int st = roll(0xFD, l, 24);
          if (st != 1) continue;
          C2 w;
          w.l = l;
          save(w.k);
          st = roll(0, l, 8);
          ns++;
          auto score = [&](int st) -> long {
            if (st == 2) return 30 * yd(ob.y, ob.up, ob.mu) + vyc(q);
            if (st != 1 || !ob.wet) return 1 << 28;
            return labs(ob.P - HIT - 6) + 4 * std::max(0, XX(q) - X1) + vyc(q) + 30 * yd(ob.Py, ob.up, ob.mu);
          };
          long s = score(st);
          if (st == 1 && labs(ob.P - HIT) < bestP) bestP = labs(ob.P - HIT);
          auto win = [&](const vector<Fr> &l) {
            vector<Fr> full = log;
            full.insert(full.end(), l.begin(), l.end());
            hits++;
            char fn[200];
            snprintf(fn, 200, "%s-%02X-%llu-%llu.txt", out, LEV, (unsigned long long)seed, (unsigned long long)hits);
            printf("HIT %s f%zu x %04X y %04X mus %04X\n", fn, full.size(), ob.x, ob.y, R(q, 0xDC20) | R(q, 0xDC21) << 8);
            fflush(stdout);
            FILE *h = fopen(fn, "w");
            fprintf(h, "# level %02X %02X\n", LEV, off);
            for (auto &z : boot) fprintf(h, "%02X %d\n", z.pad, z.pause);
            for (auto &f : full) fprintf(h, "%02X %d\n", f.pad, f.pause);
            fclose(h);
            won = true;
          };
          if (st == 1 && ob.wet && labs(ob.P - HIT) < 3500 && yd(ob.Py, ob.up, ob.mu) < 60) {
            int k = (int)((ob.P - HIT + 6000) / 60);
            auto it = bins.find(k);
            if (it == bins.end() || it->second.s > s) {
              St z;
              z.l.assign(l.begin() + g0.l.size(), l.end());
              z.g = &g0;
              z.s = s;
              z.tries = 0;
              bins[k] = z;
            }
          }
          bestS = std::min(bestS, s);
          if (s < bV && st > 0) {
            bV = s;
            bL.assign(l.begin() + g0.l.size(), l.end());
            bG = &g0;
          }
          if (s == 0 && bV != 0) {
            bV = 0;
            bL.assign(l.begin() + g0.l.size(), l.end());
            bG = &g0;
            won = true;
            break;
          }
          if (s < 1500) {
            near++;
            long b3 = s;
            for (int a = 0; a < 7 && !won; a++)
              for (int b = 0; b < 7 && !won; b++) {
                load(w.k);
                vector<Fr> l2 = w.l;
                int st2 = -1;
                for (int i = 0; i < 8; i++) {
                  Fr f{MV[i == 0 ? a : b], 0};
                  l2.push_back(f);
                  ob.P = -1;
                  ob.Pfc = -1;
                  frame(q, f, ob);
                  if (ob.hit) {
                    st2 = 2;
                    break;
                  }
                  if (ob.ram) break;
                  if (ob.Pfc == 0) {
                    st2 = 1;
                    break;
                  }
                }
                long s2 = score(st2);
                ns++;
                if (s2 < b3) b3 = s2;
                if (s2 < bV && st2 > 0) {
                  bV = s2;
                  bL.assign(l2.begin() + g0.l.size(), l2.end());
                  bG = &g0;
                }
                if (s2 == 0) {
                  bV = 0;
                  bL.assign(l2.begin() + g0.l.size(), l2.end());
                  bG = &g0;
                  won = true;
                }
              }
            bestS = std::min(bestS, b3);
            if (b3 < 900) budget = std::min(24.0, budget + 1);
          }
        }
      }
      long v0 = bV;
      long evl = 0;
      if (bV < 2500) {
        double t1 = T(), lim1 = bV < 400 ? 90 : 40;
        snap = e;
        vector<Fr> cl;
        long cur = 0, bs = bV;
        int stale = 0;
        Obs oo;
        int used = 0;
        const G *cg = nullptr;
        int ck = 0, left = 0;
        auto setcur = [&](const vector<Fr> &l) {
          CA[0].s = cg->k.s;
          CA[0].a = cg->k.a;
          CA[0].b = cg->k.b;
          CA[0].c = cg->k.c;
          cused = 1;
          int u;
          auto l3 = l;
          l3.resize(LEN, Fr{0xff, 0});
          cur = evalc(l3, 0, oo, u, q);
          take(0, u);
          cl = l3;
          return cur;
        };
        int got = 0;
        std::map<int, int> DP, DY;
        std::set<long> EX;
        std::set<u64> seenh;
        if (bV == 0) {
          St z;
          z.l = bL;
          z.g = bG;
          z.s = 0;
          z.tries = 0;
          bins[100] = z;
        }
        while (T() - t1 < lim1) {
          evl++;
          if (left-- <= 0) {
            double bw = 1e18;
            ck = -1;
            for (auto &[k, z] : bins) {
              double w = z.tries * 500.0 + z.s + g.r(400);
              if (w < bw) {
                bw = w;
                ck = k;
              }
            }
            auto &z = bins[ck];
            z.tries++;
            cg = z.g;
            setcur(z.l);
            left = 350;
          }
          double Te = (evl / 350) % 3 == 0 ? 120 : 40;
          auto l = cl;
          int U = std::max(cused, 8), lo2 = LEN, m = 1 + g.r(3);
          while (m-- > 0) {
            int span = g.r(3) == 0 ? U : g.r(2) ? 12 : 28;
            int a = std::max(0, U - 1 - (int)g.r(std::min(span, U))), n = 1 + g.r(6);
            lo2 = std::min(lo2, a);
            switch (g.r(4)) {
            case 0: {
              int k = g.r(6);
              for (int i = a; i < a + n && i < LEN; i++) l[i].pad ^= 1 << k;
              break;
            }
            case 1: {
              u8 x = 0xff ^ (1 << g.r(6));
              if (g.r(2)) x &= ~0x10;
              for (int i = a; i < a + n && i < LEN; i++) l[i].pad = x;
              break;
            }
            case 2:
              l.insert(l.begin() + a, l[a]);
              l.pop_back();
              break;
            case 3:
              l[a].pad ^= 1 << g.r(6);
              break;
            }
          }
          if (g.r(4) == 0) {
            int a = U - 1 - (int)g.r(3);
            if (a >= 0) {
              bool any = false;
              for (auto &z : l) {
                any |= z.pause;
                z.pause = 0;
              }
              if (!any || g.r(2)) l[a].pause = 1;
              lo2 = std::min(lo2, std::max(0, U - 4));
            }
          }
          for (auto &z : l) {
            if ((z.pad & 3) == 0) z.pad |= 1;
            if ((z.pad & 12) == 0) z.pad |= 4;
          }
          for (int i = 0; i < lo2 && i < LEN; i++)
            if (l[i].pad != cl[i].pad || l[i].pause != cl[i].pause) {
              lo2 = i;
              break;
            }
          long s2 = evalc(l, lo2, oo, used, q);
          if (oo.P > 0) {
            long dP = oo.P - HIT;
            int dy = yd(oo.Py, oo.up, oo.mu);
            if (labs(dP) < 800) {
              DP[(dP + 800) / 100]++;
              if (dy == 0) DY[(dP + 800) / 100]++;
            }
            if (dy == 0 && labs(dP) < 400) EX.insert(dP);
          }
          if (s2 <= cur - Te * std::log((g.r(1000000) + 1) / 1e6)) {
            take(lo2, used);
            cur = s2;
            cl = l;
          }
          if (s2 < bs) {
            if (s2 < 400 && bs >= 400) lim1 += 180;
            bs = s2;
          }
          if (oo.P > 0 && !oo.hit && oo.wet && labs(oo.P - HIT) < 3500 && yd(oo.Py, oo.up, oo.mu) < 60) {
            int k = (int)((oo.P - HIT + 6000) / 60);
            auto it = bins.find(k);
            if (it == bins.end()) {
              St z;
              z.l = l;
              z.g = cg;
              z.s = s2;
              z.tries = 0;
              bins[k] = z;
            } else if (it->second.s > s2) {
              it->second.l = l;
              it->second.g = cg;
              it->second.s = s2;
            }
          }
          if (s2 == 0) {
            int C, mx = 0, my = 0;
            bool pz = false;
            for (int i = 0; i < used; i++) pz |= l[i].pause;
            int dl = delay(q, C, pz);
            int mm = 99;
            if (dl >= 60) {
              int bb = 999;
              for (int i = 0; i < 62; i++) {
                int a = R(ckm, 0xD000 + 3 * i), y9 = R(ckm, 0xD001 + 3 * i);
                if (R(ckm, 0xD002 + 3 * i) == 0x40 && R(ckm, 0xD005 + 3 * i) == 0x42 && R(ckm, 0xD004 + 3 * i) == y9) {
                  int d = 4 * abs(y9 - 0xB2) + abs(a - 0xE5);
                  if (d < bb) {
                    bb = d;
                    mx = a - 0xE5;
                    my = y9 - 0xB2;
                    mm = bb + (i ? 8 : 0);
                  }
                }
              }
            }
            u64 hh = (u64)(R(q, 0xDCAA) | R(q, 0xDCAB) << 8) << 32 | (u64)oo.x << 16 | (u64)(dl & 0xffff);
            if (seenh.insert(hh).second) {
              vector<Fr> b2(l.begin(), l.begin() + used);
              vector<Fr> full = log;
              full.insert(full.end(), cg->l.begin(), cg->l.end());
              full.insert(full.end(), b2.begin(), b2.end());
              hits++;
              got++;
              if (got == 1) lim1 += 45;
              char fn[200];
              snprintf(fn, 200, "%s-%02X-%llu-%llu.txt", out, LEV, (unsigned long long)seed, (unsigned long long)hits);
              printf("HIT %s f%zu x %04X y %04X delay %d C %02X pause %d camera off by %d,%d vy %d%s\n", fn, full.size(), oo.x,
                     oo.y, dl, C, (int)pz, mx, my, (int)(int16_t)(q.s.ram[0x1406] | q.s.ram[0x1407] << 8),
                     dl >= 60 && abs(my) <= 0 && abs(mx) <= 12 ? " *** GOOD" : "");
              fflush(stdout);
              FILE *h = fopen(fn, "w");
              fprintf(h, "# level %02X %02X\n", LEV, off);
              for (auto &z : boot) fprintf(h, "%02X %d\n", z.pad, z.pause);
              for (auto &f : full) fprintf(h, "%02X %d\n", f.pad, f.pause);
              fclose(h);
            }
          }
          stale++;
        }
        bestS = std::min(bestS, bs);
        printf("bins %zu ", bins.size());
        printf("dP/100 from -800:");
        for (int i = 0; i < 16; i++) printf(" %d/%d", DP[i], DY[i]);
        printf(" | y ok dP:");
        int n = 0;
        for (long x : EX)
          if (n++ < 30) printf(" %ld", x);
        puts("");
      }
      if (evl) printf("local from %ld to %ld, %ld evals | ", v0, bestS, evl);
      printf("grown %.0f trials %ld evals %ld near %d bestP %ld best %ld in %.0fs f%zu\n", pop[0].w - HIT, trials, ns, near,
             bestP, bestS, T() - tg, log.size());
      fflush(stdout);
      evals += ns;
      restore();
    }
  }
  printf("runs %llu arrived %llu zeros %llu; P/6000:", (unsigned long long)runs, (unsigned long long)arr,
         (unsigned long long)zeros);
  for (auto z : ph) printf(" %llu", (unsigned long long)z);
  puts("");
  printf("cands %llu usable %llu evals %llu hits %llu ram %llu\n", (unsigned long long)cand, (unsigned long long)ok,
         (unsigned long long)evals, (unsigned long long)hits, (unsigned long long)rams);
}
