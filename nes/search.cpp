// Beam search through a level of SMB3, starting after the movie "prefix". This is how movie-1-1.txt was made, piece by piece.
// usage: search smb3.nes prefix.txt out.txt beam seed step seconds fast
#include "nes.h"
#include <algorithm>
#include <memory>
#include <map>
#include <chrono>
struct Nd {
  Nes e;
  std::vector<u8> in;
  double sc;
};
int main(int c, char **v) {
  Cart k;
  if (!k.load(v[1])) return 1;
  int B = atoi(v[4]);
  unsigned sd = atoi(v[5]);
  int ST = atoi(v[6]);
  double SEC = atof(v[7]);
  bool fast = atoi(v[8]);
  auto r = std::make_unique<Nd>();
  r->e.power(&k);
  r->e.fast = fast;
  {
    FILE *f = fopen(v[2], "r");
    int n;
    unsigned p;
    while (fscanf(f, "%d %x", &n, &p) == 2)
      while (n--) {
        r->e.pads[0] = p;
        r->e.runframe();
      }
    fclose(f);
  }
  auto X = [](Nes &e) { return e.ram[0x75] << 8 | e.ram[0x90]; };
  auto Y = [](Nes &e) { return e.ram[0x87] << 8 | e.ram[0xA2]; };
  printf("start x %04X y %04X\n", X(r->e), Y(r->e));
  std::vector<std::unique_ptr<Nd>> bm;
  bm.push_back(std::move(r));
  static const u8 A[] = {0x82, 0x83, 0x80, 0x81, 0x82, 0x83, 0x00, 0x40, 0x02, 0x22};
  auto T0 = std::chrono::steady_clock::now();
  int best = 0;
  long T = 0;
  std::unique_ptr<Nd> bst;
  int stall = 0;
  auto rnd = [&] {
    sd = sd * 1103515245u + 12345;
    return (sd >> 16) & 0x7fff;
  };
  while (!bm.empty()) {
    std::vector<std::unique_ptr<Nd>> nx;
    for (auto &b : bm)
      for (int a = 0; a < (int)sizeof A; a++) {
        if (a >= 4 && a < 6) continue;
        if (a >= 6 && rnd() % 3) continue;
        auto q = std::make_unique<Nd>(*b);
        bool dead = false;
        for (int i = 0; i < ST && !dead; i++) {
          q->e.pads[0] = A[a];
          q->e.runframe();
          T++;
          q->in.push_back(A[a]);
          if (q->e.ram[0xF1] || Y(q->e) > 0x1A0 && Y(q->e) < 0x8000) dead = true;
        }
        if (dead) continue;
        int xv = (int8_t)q->e.ram[0xBD];
        q->sc = X(q->e) + xv * 0.8 + (rnd() % 100) * 0.03;
        nx.push_back(std::move(q));
      }
    if (nx.empty()) {
      puts("all dead");
      break;
    }
    std::sort(nx.begin(), nx.end(), [](auto &a, auto &b) { return a->sc > b->sc; });
    std::map<int, int> seen;
    bm.clear();
    for (auto &q : nx) {
      int key = (X(q->e) / 6) << 12 ^ (Y(q->e) / 12) << 4 ^ (((int8_t)q->e.ram[0xBD] + 64) / 16);
      if (seen[key]++) continue;
      bm.push_back(std::move(q));
      if ((int)bm.size() >= B) break;
    }
    int x = X(bm[0]->e);
    if (x > best) {
      best = x;
      stall = 0;
      bst = std::make_unique<Nd>(*bm[0]);
    } else stall++;
    double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
    if (el > SEC || stall > 40) break;
  }
  printf("best x %04X after %zu frames, y %04X, sim frames %ld\n", best, bst->in.size(), Y(bst->e), T);
  FILE *o = fopen(v[3], "w");
  FILE *p = fopen(v[2], "r");
  char ln[80];
  while (fgets(ln, 80, p)) fputs(ln, o);
  for (size_t i = 0; i < bst->in.size();) {
    size_t j = i;
    while (j < bst->in.size() && bst->in[j] == bst->in[i]) j++;
    fprintf(o, "%zu %x\n", j - i, bst->in[i]);
    i = j;
  }
  fclose(o);
}
