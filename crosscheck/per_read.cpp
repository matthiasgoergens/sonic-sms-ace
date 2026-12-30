#include "../core/common.h"
// usage: per_read sonic.sms run.txt out-per-read.txt out-loops.txt
// run file -> pad per normal read, and where each pause interrupt lands (reads so far, pc, how often that pc ran since the last read)
int main(int c, char **v) {
  auto rom = loadf(v[1]);
  FILE *f = fopen(v[2], "r");
  int lev = -1, off = 0; // a run without the header line sets nothing by hand
  if (fscanf(f, "# level %x %x", &lev, &off) != 2) rewind(f);
  vector<std::pair<int, int>> l;
  unsigned a, b;
  while (fscanf(f, "%x %u", &a, &b) == 2) l.push_back({(int)a, (int)b});
  fclose(f);
  FILE *o = fopen(v[3], "w"), *g = fopen(v[4], "w");
  static SMS e;
  e.init(rom.data(), rom.size());
  bool in = false;
  int n = 0;
  std::map<int, int> occ;
  if (lev >= 0) fprintf(o, "L %02X %02X\n", lev, off);
  for (size_t i = 0; i < l.size() + 4; i++) {
    e.s.pdc = i < l.size() ? l[i].first : 0xff;
    e.s.pause = i < l.size() ? l[i].second : 0;
    u32 fr = e.s.frame;
    while (e.s.frame == fr) {
      if (e.s.pc == 0x1CED && !in && lev >= 0) {
        R(e, 0xD23E) = lev;
        R(e, 0xD223) = off;
        in = true;
      }
      if (e.s.pc == 0x05A7) {
        fprintf(o, "R %02X\n", e.s.pdc);
        n++;
        occ.clear();
      }
      if (e.s.pc == 0x4A23) {
        u32 h = 0;
        for (int k = 0x1200; k < 0x1C00; k++) h = h * 31 + e.s.ram[k];
        fprintf(g, "%d %02X %08X\n", n, R(e, 0xD223), h);
      }
      if (e.s.pc == 0x91EB && e.s.bank[2] == 15) printf("HIT after read %d\n", n);
      u16 pc = e.s.pc;
      occ[pc]++;
      int np = e.s.nmi_pend;
      e.step();
      if (e.s.pc == 0x66 && np) {
        fprintf(o, "N %d %04X %d\n", n, pc, occ[pc]);
        printf("pause interrupt after read %d at %04X (%d)\n", n, pc, occ[pc]);
      }
      if (e.s.pc >= 0xC000) {
        printf("RAM %04X after read %d frame %u\n", e.s.pc, n, e.s.frame);
        fclose(o);
        fclose(g);
        return 0;
      }
    }
  }
}
