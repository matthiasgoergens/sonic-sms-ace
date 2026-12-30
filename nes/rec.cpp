// Records the state of the picture and sound chips for every frame of a movie, and the pictures themselves (one NES colour per pixel).
// usage: rec smb3.nes movie.txt out.cap out.fb first-frame last-frame
#include "nes.h"
#include "cap.h"
#include <memory>
int main(int c, char **v) {
  Cart k;
  k.load(v[1]);
  static Nes e;
  e.power(&k);
  static u8 fb[256 * 240];
  e.fb = fb;
  int F0 = atoi(v[5]), F1 = atoi(v[6]);
  FILE *f = fopen(v[2], "r"), *o = fopen(v[3], "wb"), *g = fopen(v[4], "wb");
  int n;
  unsigned p;
  int fr = 0;
  while (fscanf(f, "%d %x", &n, &p) == 2)
    while (n--) {
      e.pads[0] = p;
      Cap3 s;
      memset(&s, 0, sizeof s);
      bool a = false, b = false;
      u64 F = e.frame;
      while (e.frame == F) {
        e.step();
        if (!a && e.sl >= 1 && e.sl < 20) {
          a = true;
          s.X = ((e.t & 0x400) ? 256 : 0) + (e.t & 31) * 8 + e.fx;
          int y = ((e.v >> 5) & 31) * 8 + ((e.v >> 12) & 7) + ((e.v & 0x800) ? 240 : 0);
          s.Y = (y + 480 - e.sl - (e.dot > 256 ? 1 : 0)) % 480;
        }
        if (!b && e.sl >= 60 && e.sl < 200) {
          b = true;
          memcpy(s.nt, e.vram, 2048);
          memcpy(s.pal, e.pal, 32);
          memcpy(s.oam, e.oam, 256);
          for (int i = 0; i < 8; i++) s.bank[i] = e.chr4(i * 1024) >> 10;
          s.on = (e.mask & 0x18) == 0x18 ? 1 : 0;
          s.left = (e.mask & 6) == 6;
          s.h16 = !!(e.ctrl & 0x20);
          s.mir = e.mmir;
          s.sprhi = !!(e.ctrl & 8);
          s.bghi = !!(e.ctrl & 0x10);
          for (int q = 0; q < 2; q++) {
            int vol = (e.r[4 * q] & 0x10) ? e.r[4 * q] & 15 : e.envd[q];
            if (!e.len[q] || e.per[q] < 8 || (!(e.r[1 + 4 * q] & 8) && e.swt(q) > 0x7FF)) vol = 0;
            int t = e.per[q] + 1;
            while (t > 1023) t >>= 1;
            s.tone[q] = t;
            s.vol[q] = vol;
          }
          int t = 2 * (e.per[2] + 1);
          while (t > 1023) t >>= 1;
          s.tone[2] = t;
          s.vol[2] = (e.len[2] && e.lin && e.per[2] >= 2) ? 9 : 0;
          int nv = e.len[3] ? ((e.r[0xC] & 0x10) ? e.r[0xC] & 15 : e.envd[3]) : 0;
          int np = NPER[e.r[0xE] & 15];
          s.noise = np <= 256 ? 0 : np <= 600 ? 1 : 2;
          bool dm = e.dlen > 0 || !e.dsil;
          if (dm && nv < 7) {
            nv = 7;
            s.noise = 2;
          }
          s.vol[3] = nv;
        }
      }
      fr++;
      if (fr >= F0 && fr < F1) {
        fwrite(&s, 1, sizeof s, o);
        fwrite(fb, 1, 256 * 192, g);
      }
    }
  printf("frames %d\n", fr);
}
