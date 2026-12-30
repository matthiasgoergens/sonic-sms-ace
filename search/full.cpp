#include "../core/common.h"
// Joins a hit file and the button presses found by reach7 into one file with pad and pause for every frame.
// usage: TT=frames-until-EDA0 full sonic.sms hit.txt UP out.txt inputs...   (TT and the inputs are printed by reach7)
int main(int c, char **v) {
  auto rom = loadf(v[1]);
  FILE *h = fopen(v[2], "r");
  int UP = atoi(v[3]);
  std::vector<int> in;
  for (int i = 5; i < c; i++) in.push_back(strtol(v[i], 0, 16));
  FILE *o = fopen(v[4], "w");
  char ln[200];
  std::vector<std::pair<int, int>> l;
  std::string hd;
  while (fgets(ln, 200, h)) {
    unsigned p, z;
    if (ln[0] == '#') {
      hd += ln;
      continue;
    }
    if (sscanf(ln, "%x %u", &p, &z) == 2) l.push_back({(int)p, (int)z});
  }
  fclose(h);
  // find the frame of the hit
  static SMS e;
  e.init(rom.data(), rom.size());
  int lev = 9, off = 0;
  sscanf(hd.c_str(), "# level %x %x", &lev, &off);
  bool in1 = false, hit = false;
  size_t i = 0;
  for (; i < l.size() + 3 && !hit; i++) {
    if (i >= l.size()) l.push_back({0xff, 0});
    e.s.pdc = l[i].first;
    e.s.pause = l[i].second;
    u32 fr = e.s.frame;
    while (e.s.frame == fr) {
      if (e.s.pc == 0x1CED && !in1) {
        R(e, 0xD23E) = lev;
        R(e, 0xD223) = off;
        in1 = true;
      }
      if (e.s.pc == 0x91EB && e.s.bank[2] == 15) hit = true;
      e.step();
    }
  }
  l.resize(i);
  size_t n0 = l.size();
  for (int k = 0; k < UP + 3; k++) l.push_back({0xff, k == UP || k == UP + 1});
  int t = 0, T = atoi(getenv("TT"));
  for (int m : in) {
    int ST = t < T - 40 ? 4 : 2;
    for (int k = 0; k < ST; k++) l.push_back({m, 0});
    t += ST;
  }
  fprintf(o, "%s", hd.c_str());
  for (auto &[a, b] : l) fprintf(o, "%02X %d\n", a, b);
  fclose(o);
  printf("hit in frame %zu, frames %zu\n", n0, l.size());
}
