// Runs a CP/M test program such as zexall.com on the processor core. usage: zex zexall.com
#include "sms.h"
int main(int c, char **v) {
  static u8 m[65536];
  static SMS e;
  static u8 dummy[0x8000];
  e.init(dummy, 0x8000);
  e.flat = true;
  e.flatmem = m;
  FILE *f = fopen(v[1], "rb");
  fread(m + 0x100, 1, 0xf000, f);
  fclose(f);
  m[0] = 0x76;
  m[5] = 0xc9;
  m[6] = 0;
  m[7] = 0xf0;
  e.s.pc = 0x100;
  e.s.sp = 0xf000;
  while (e.s.pc) {
    if (e.s.pc == 5) {
      if (e.s.bc.b.l == 2) putchar(e.s.de.b.l);
      else if (e.s.bc.b.l == 9)
        for (u16 a = e.s.de.w; m[a] != '$'; a++) putchar(m[a]);
      fflush(stdout);
    }
    e.step();
  }
  printf("\ncycles %llu\n", (unsigned long long)e.s.cyc);
}
