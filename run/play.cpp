#include "../core/common.h"
// Plays the run from power-on. Once the game runs its own memory as code, the controller gives one byte of the loader per read.
// usage: play sonic.sms run.txt loader-test.bin   (the test program writes DE AD BE to C800)
int main(int c, char **v) {
  auto rom = loadf(v[1]);
  auto pay = loadf(v[3]);
  pay.resize(1 << 20, 0xff);
  static SMS e;
  e.init(rom.data(), rom.size());
  int lev = -1, off = 0; // a run without the header line sets nothing by hand
  std::vector<std::pair<u8, u8>> l;
  {
    FILE *h = fopen(v[2], "r");
    char ln[200];
    while (fgets(ln, 200, h)) {
      unsigned p, z;
      if (sscanf(ln, "# level %x %x", &lev, &off) == 2) continue;
      if (sscanf(ln, "%x %u", &p, &z) == 2) l.push_back({(u8)p, (u8)z});
    }
    fclose(h);
  }
  bool in = false, run = false;
  int np = 0, ud = 0;
  for (auto &[a, b] : l) {
    np += b;
    ud += ((a & 3) == 0) || ((a & 12) == 0);
  }
  printf("frames %zu pause frames %d frames with opposite directions %d\n", l.size(), np, ud);
  for (size_t i = 0; i < l.size() + 300; i++) {
    e.s.pdc = i < l.size() ? l[i].first : 0xff;
    e.s.pause = i < l.size() ? l[i].second : 0;
    u32 fr = e.s.frame;
    while (e.s.frame == fr) {
      if (e.s.pc == 0x1CED && !in && lev >= 0) {
        R(e, 0xD23E) = lev;
        R(e, 0xD223) = off;
        in = true;
        printf("level set at frame %u\n", e.s.frame);
      }
      if (e.s.pc == 0x91EB && e.s.bank[2] == 15) printf("hit at frame %u\n", e.s.frame);
      if (e.s.pc == 0xEDA0 && e.s.lastpc == 0x450A && !run) {
        run = true;
        printf("EDA0 at frame %u, sprites %02X %02X %02X %02X\n", e.s.frame, R(e, 0xD000), R(e, 0xD001), R(e, 0xD003),
               R(e, 0xD004));
        e.stream = pay.data();
        e.spos = 0;
      }
      e.step();
      if (run && R(e, 0xC800) == 0xDE && R(e, 0xC801) == 0xAD && R(e, 0xC802) == 0xBE) {
        printf("STAGE 3 RAN at frame %u after %u controller bytes\n", e.s.frame, e.spos);
        return 0;
      }
    }
  }
  puts("no");
}
