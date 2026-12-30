// Small Master System core for glitch hunting. State is one flat struct: savestate = memcpy.
#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#ifndef VOFF
#define VOFF 199
#endif
#ifndef HOFF
#define HOFF 200
#endif
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
enum { CF = 1, NF = 2, PF = 4, XF = 8, HF = 16, YF = 32, ZF = 64, SF = 128 };
union RP {
  u16 w;
  struct {
    u8 l, h;
  } b;
};
struct State {
  RP af, bc, de, hl, ix, iy, wz;
  u16 sp, pc;
  u16 af2, bc2, de2, hl2;
  u8 i, r, r7, im, iff1, iff2, ei_delay, halted;
  u64 cyc; // CPU cycles since power-on
  u8 ram[0x2000];
  u8 bank[3];
  u8 mapctl;
  // VDP
  u8 vram[0x4000], cram[32], vreg[16];
  u16 vaddr;
  u8 vcode, vlatch, vfirst, vbuf, vstat;
  u8 lcnt, lpend;
  int line;
  u32 linecyc; // cycles into the line
  u8 vscroll_l;
  u32 frame;
  // input: active low as on the ports
  u8 pdc, pdd;
  u8 pause;
  u8 nmi_line;
  u8 nmi_pend;
  u8 pal;
  u16 lastpc;
};
struct SMS {
  State s;
  const u8 *rom;
  u32 romsize;
  u32 bmask;
  bool flat = false; // flat 64K RAM for CPU tests
  u8 *flatmem = nullptr;
  // hooks (cheap when null)
  void (*on_write)(SMS &, u16, u8) = nullptr;
  void (*on_vram)(SMS &, u16, u8) = nullptr;
  void (*on_psg)(SMS &, u8) = nullptr;
  void *user = nullptr;
  const u8 *stream = nullptr;
  u32 spos = 0; // stream: one pad byte per controller read
  int lines() const { return s.pal ? 313 : 262; }
  void init(const u8 *r, u32 n) {
    rom = r;
    romsize = n;
    bmask = n / 0x4000 - 1;
    reset();
  }
  void reset() {
    memset(&s, 0, sizeof s);
    s.bank[0] = 0;
    s.bank[1] = 1;
    s.bank[2] = 2;
    s.sp = 0xDFF0;
    s.af.w = s.bc.w = s.de.w = s.hl.w = 0;
    s.pdc = s.pdd = 0xff;
    s.lcnt = 0xff;
    s.vreg[10] = 0xff;
  }
  inline u8 rd(u16 a) {
    if (flat) return flatmem[a];
    if (a < 0x400) return rom[a];
    if (a < 0xC000) return rom[((u32)(s.bank[a >> 14] & bmask) << 14) | (a & 0x3fff)];
    return s.ram[a & 0x1fff];
  }
  inline void wr(u16 a, u8 v) {
    if (flat) {
      flatmem[a] = v;
      return;
    }
    if (on_write) on_write(*this, a, v);
    if (a >= 0xC000) {
      s.ram[a & 0x1fff] = v;
      if (a >= 0xFFFC) {
        if (a == 0xFFFC) s.mapctl = v;
        else s.bank[a - 0xFFFD] = v;
      }
    }
  }
  inline u16 rd16(u16 a) { return rd(a) | rd(a + 1) << 8; }
  inline void wr16(u16 a, u16 v) {
    wr(a, v & 255);
    wr(a + 1, v >> 8);
  }
  u8 vcounter() {
    int l = s.line + (s.linecyc >= VOFF);
    if (l >= lines()) l = 0; // the V counter steps together with the frame interrupt, 25 cycles before pixel 0
    if (!s.pal) { return l <= 0xDA ? l : l - 6; } // 192-line NTSC: 00-DA,D5-FF
    return l <= 0xF2 ? l : l - 57;                // PAL: 00-F2,BA-FF
  }
  u8 in(u8 p) {
    if (flat) return 0;
    if ((p & 0xC1) == 0x40) return vcounter();
    if ((p & 0xC1) == 0x41) {
      int h = (int)(s.linecyc * 3 / 4);
      return h > 0x93 ? (u8)(h + 0xE9 - 0x94) : (u8)h;
    } // approximate
    if ((p & 0xC1) == 0x80) {
      s.vfirst = 0;
      u8 v = s.vbuf;
      s.vbuf = s.vram[s.vaddr & 0x3fff];
      s.vaddr++;
      return v;
    }
    if ((p & 0xC1) == 0x81) {
      u8 v = s.vstat | 0x1f;
      s.vstat = 0;
      s.lpend = 0;
      s.vfirst = 0;
      return v;
    }
    if ((p & 0xC1) == 0xC0) {
      if (stream) return stream[spos++ & 1023];
      return s.pdc;
    }
    if ((p & 0xC1) == 0xC1) return s.pdd;
    return 0xff;
  }
  void out(u8 p, u8 v) {
    if (flat) return;
    if ((p & 0xC0) == 0x40) {
      if (on_psg) on_psg(*this, v);
      return;
    }
    if ((p & 0xC1) == 0x80) {
      s.vfirst = 0;
      s.vbuf = v;
      if (s.vcode == 3) s.cram[s.vaddr & 31] = v;
      else {
        if (on_vram) on_vram(*this, s.vaddr & 0x3fff, v);
        s.vram[s.vaddr & 0x3fff] = v;
      }
      s.vaddr = (s.vaddr + 1) & 0x3fff;
    } else if ((p & 0xC1) == 0x81) {
      if (!s.vfirst) {
        s.vlatch = v;
        s.vfirst = 1;
        s.vaddr = (s.vaddr & 0x3f00) | v;
      } else {
        s.vfirst = 0;
        s.vcode = v >> 6;
        s.vaddr = ((v & 0x3f) << 8) | s.vlatch;
        if (s.vcode == 0) {
          s.vbuf = s.vram[s.vaddr & 0x3fff];
          s.vaddr = (s.vaddr + 1) & 0x3fff;
        } else if (s.vcode == 2) s.vreg[v & 15] = s.vlatch;
      }
    }
  }
  inline bool intline() { return ((s.vstat & 0x80) && (s.vreg[1] & 0x20)) || (s.lpend && (s.vreg[0] & 0x10)); }
  // Frame interrupt and line counter tick at cycle 202 of a line (607 of 684 master clocks, measured by others on a console);
  // the pause line is looked at once per frame, 611 master clocks into the line before the last.
  // Frame interrupt at VOFF, line counter at HOFF, pause sample with the line counter (all in CPU cycles of the line).
  inline void tick(u32 n) {
    s.cyc += n;
    u32 a = s.linecyc, b = a + n;
    if (b >= (VOFF < HOFF ? VOFF : HOFF)) {
      if (a < VOFF && b >= VOFF) evv();
      if (a < HOFF && b >= HOFF) evh();
    }
    if (b >= 228) {
      s.linecyc = b - 228;
      s.line++;
      if (s.line >= lines()) {
        s.line = 0;
        s.frame++;
      }
    } else s.linecyc = b;
  }
  void evv() {
    if (s.line == 192) s.vstat |= 0x80;
  }
  void evh() {
    int l = s.line + 1;
    if (l >= lines()) l = 0; // counted by the V value that starts here
    if (l <= 192) {
      if (s.lcnt-- == 0) {
        s.lcnt = s.vreg[10];
        s.lpend = 1;
      }
    } else s.lcnt = s.vreg[10];
    if (s.line == lines() - 2) {
      if (s.pause && !s.nmi_line) s.nmi_pend = 1;
      s.nmi_line = s.pause;
    }
  }
  // one instruction (or interrupt acceptance); returns cycles
  int step();
  int exec();
  void render(u8 *rgb, int y0 = 0, int y1 = 192); // 256x192
};
