#include "sms.h"
void SMS::render(u8 *o, int y0, int y1) { // end-of-frame picture, no mid-frame effects: only for looking
  auto px = [&](int x, int y, int ci) {
    u8 v = s.cram[ci & 31];
    u8 *q = o + (y * 256 + x) * 3;
    q[0] = (v & 3) * 85;
    q[1] = (v >> 2 & 3) * 85;
    q[2] = (v >> 4 & 3) * 85;
  };
  u16 nt = (s.vreg[2] & 0x0e) << 10, sat = (s.vreg[5] & 0x7e) << 7;
  static u8 pri[256];
  for (int y = y0; y < y1; y++) {
    memset(pri, 0, 256);
    if (!(s.vreg[1] & 0x40)) {
      for (int x = 0; x < 256; x++) px(x, y, 16 + (s.vreg[7] & 15));
      continue;
    }
    int hs = (y < 16 && (s.vreg[0] & 0x40)) ? 0 : s.vreg[8];
    for (int x = 0; x < 256; x++) {
      int sx = (x - hs) & 255, sy = (y + ((x >= 192 && (s.vreg[0] & 0x80)) ? 0 : s.vreg[9])) % 224;
      u16 e = s.vram[nt + (sy / 8) * 64 + (sx / 8) * 2] | s.vram[nt + (sy / 8) * 64 + (sx / 8) * 2 + 1] << 8;
      int ty = (e & 0x400) ? 7 - (sy & 7) : sy & 7, tx = (e & 0x200) ? sx & 7 : 7 - (sx & 7);
      const u8 *t = &s.vram[(e & 511) * 32 + ty * 4];
      int c = 0;
      for (int b = 0; b < 4; b++) c |= (t[b] >> tx & 1) << b;
      if ((e & 0x1000) && c) pri[x] = 1;
      px(x, y, c + ((e & 0x800) ? 16 : 0));
    }
    int h = (s.vreg[1] & 2) ? 16 : 8, cnt = 0;
    u8 done[256] = {0};
    for (int i = 0; i < 64; i++) {
      int sy = s.vram[sat + i];
      if (sy == 0xd0) break;
      sy = (sy + 1) & 255;
      if (sy > 240) sy -= 256;
      if (y < sy || y >= sy + h) continue;
      if (++cnt > 8) break;
      int sx = s.vram[sat + 128 + i * 2] - ((s.vreg[0] & 8) ? 8 : 0), n = s.vram[sat + 129 + i * 2];
      if (h == 16) n &= ~1;
      if (s.vreg[6] & 4) n |= 256;
      const u8 *t = &s.vram[(n * 32 + (y - sy) * 4) & 0x3fff];
      for (int k = 0; k < 8; k++) {
        int X = sx + k;
        if (X < 0 || X > 255 || done[X]) continue;
        int c = 0;
        for (int b = 0; b < 4; b++) c |= (t[b] >> (7 - k) & 1) << b;
        if (!c) continue;
        done[X] = 1;
        if (!pri[X]) px(X, y, 16 + c);
      }
    }
    if (s.vreg[0] & 0x20)
      for (int x = 0; x < 8; x++) px(x, y, 16 + (s.vreg[7] & 15));
  }
}
