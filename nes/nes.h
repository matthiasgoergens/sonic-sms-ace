// Small cycle-stepped NES (NTSC; NROM, MMC1 and MMC3) for route search. All state is plain data: copy = savestate.
#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <functional>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;

struct Cart {
  std::vector<u8> prg, chr;
  int mapper = 0;
  bool chrram = false;
  u8 hdrmir = 0;
  bool load(const char *fn) {
    FILE *f = fopen(fn, "rb");
    if (!f) return false;
    u8 h[16];
    if (fread(h, 1, 16, f) != 16) return false;
    prg.resize(h[4] * 16384);
    if (fread(prg.data(), 1, prg.size(), f) != prg.size()) return false;
    chr.resize(h[5] ? h[5] * 8192 : 8192);
    chrram = !h[5];
    if (h[5]) (void)!fread(chr.data(), 1, chr.size(), f);
    mapper = (h[6] >> 4) | (h[7] & 0xF0);
    hdrmir = h[6] & 1;
    fclose(f);
    return true;
  }
};

struct State {
  // cpu
  u16 pc;
  u8 a, x, y, s, p;
  u64 cyc;
  bool nmi_line, nmi_pend, nmi_poll, irq_line, irq_poll;
  bool jam;
  u8 ram[2048], wram[8192], bus;
  // mmc1
  u8 sh, shn, ctl, chr0, chr1, prgb;
  u64 lastw;
  // mmc3
  u8 mr[8], msel, mmir, mlat, mcnt;
  bool mrel, mien, mirq;
  // ppu
  u8 vram[2048], pal[32], oam[256], oam2[32], chr[8192];
  u16 v, t;
  u8 fx;
  bool w;
  u8 ctrl, mask, stat, oamaddr, rbuf, pbus;
  int sl, dot;
  bool odd;
  u64 frame;
  bool rend_d;
  bool sup;
  u16 bgl, bgh, atl, ath;
  u8 nt, at, lo, hi;
  u8 spl[8], sph[8], spa[8], spx[8];
  int spn;
  bool sp0;
  int spn2;
  bool sp02;
  // apu
  u8 r[0x18];
  int st[3]; // timers sq1 sq2 tri
  u8 seq[3];
  u8 len[4];
  u8 envd[4], envv[4];
  bool envs[4];
  u8 swd[2];
  bool swr[2];
  u16 per[3];
  u8 lin;
  bool linr;
  u16 nsh;
  int nst;
  u8 en;
  int fcyc;
  bool fm5, firqi, firq;
  int fwr;
  // dmc
  int dt;
  u8 dsh, dbits, dbuf, dout;
  bool dfull, dsil, dirq;
  u16 daddr, dlen;
  bool dma_req;
  // pads
  u8 pads[2], psh[2];
  bool strobe;
  u64 lastrd[2];
  u64 latches;
  u64 instr;
  bool skp;
};
static const u8 LEN[32] = {10, 254, 20, 2,  40, 4,  80, 6,  160, 8,  60, 10, 14, 12, 26, 14,
                           12, 16,  24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30};
static const u16 NPER[16] = {4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068};
static const u16 DPER[16] = {428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54};

struct Nes : State {
  const Cart *c;
  u8 *fb = nullptr; // 256*240 palette idx
  std::vector<int16_t> *snd = nullptr;
  double sacc = 0;
  int sn = 0;
  double sphase = 0;
  void (*onlatch)(Nes *, void *) = nullptr;
  void *lu = nullptr;
  void (*onwrite)(Nes *, u16, u8, void *) = nullptr;
  void *wu = nullptr;
  Nes() { memset((State *)this, 0, sizeof(State)); }
  void power(const Cart *cc, int dots = 0) {
    c = cc;
    memset((State *)this, 0, sizeof(State));
    ctl = 0x0F;
    p = 0x24;
    s = 0xFD;
    lastw = ~0ull - 5;
    if (!c->chrram) {}
    fcyc = 0;
    nsh = 1;
    dt = DPER[0];
    dbits = 8;
    dsil = true;
    sl = 0;
    dot = 0;
    for (int i = 0; i < dots; i++) ppudot();
    // reset sequence
    for (int i = 0; i < 5; i++) idle();
    pc = rd(0xFFFC);
    pc |= rd(0xFFFD) << 8;
    p |= 4;
  }
  void reset() {
    rd(pc);
    rd(pc);
    rd(0x100 | s--);
    rd(0x100 | s--);
    rd(0x100 | s--);
    p |= 4;
    ctrl = mask = 0;
    w = 0;
    rbuf = 0;
    t = 0;
    fx = 0;
    pc = rd(0xFFFC);
    pc |= rd(0xFFFD) << 8;
    wrreg(0x15, 0);
  }
  // ---- cart
  const u8 *prgp(u16 a) {
    const std::vector<u8> &P = c->prg;
    if (c->mapper == 4) {
      int n = P.size() / 8192, k = (a >> 13) & 3, b;
      if (k == 3) b = n - 1;
      else if (k == 1) b = mr[7];
      else b = ((k == 2) == !!(msel & 0x40)) ? mr[6] : n - 2;
      return &P[(b % n) * 8192 + (a & 0x1FFF)];
    }
    if (c->mapper != 1) return &P[(a & 0x7FFF) % P.size()];
    int m = (ctl >> 2) & 3, b = prgb & 15, n = P.size() / 16384;
    int k;
    if (m < 2) k = (b & ~1) | ((a >> 14) & 1);
    else if (m == 2) k = (a < 0xC000) ? 0 : b;
    else k = (a < 0xC000) ? b : n - 1;
    return &P[(k % n) * 16384 + (a & 0x3FFF)];
  }
  u32 chr4(u16 a) {
    int k = (a >> 10) & 7;
    if (msel & 0x80) k ^= 4;
    int b = k < 4 ? ((mr[k >> 1] & ~1) | (k & 1)) : mr[k - 2];
    return ((b * 1024u) + (a & 0x3FF)) % c->chr.size();
  }
  void mclk() {
    if (c->mapper != 4 || !ren()) return;
    if (!mcnt || mrel) {
      mcnt = mlat;
      mrel = false;
    } else mcnt--;
    if (!mcnt && mien) mirq = true;
  }
  u8 chrrd(u16 a) {
    a &= 0x1FFF;
    if (c->mapper == 4) return c->chr[chr4(a)];
    if (c->mapper == 1) {
      int b;
      if (ctl & 0x10) b = (a < 0x1000 ? chr0 : chr1);
      else b = (chr0 & ~1) | (a >> 12);
      u32 o = b * 4096 + (a & 0xFFF);
      return c->chrram ? chr[o & 0x1FFF] : c->chr[o % c->chr.size()];
    }
    return c->chrram ? chr[a] : c->chr[a];
  }
  void chrwr(u16 a, u8 d) {
    if (!c->chrram) return;
    a &= 0x1FFF;
    if (c->mapper == 1) {
      int b;
      if (ctl & 0x10) b = (a < 0x1000 ? chr0 : chr1);
      else b = (chr0 & ~1) | (a >> 12);
      a = (b * 4096 + (a & 0xFFF)) & 0x1FFF;
    }
    chr[a] = d;
  }
  int ntm(u16 a) {
    int t = (a >> 10) & 3;
    int m;
    if (c->mapper == 4) m = mmir ? 3 : 2;
    else if (c->mapper == 1) m = ctl & 3;
    else m = c->hdrmir ? 2 : 3;
    switch (m) {
    case 0:
      return a & 0x3FF;
    case 1:
      return 0x400 | (a & 0x3FF);
    case 2:
      return ((t & 1) << 10) | (a & 0x3FF);
    default:
      return ((t >> 1) << 10) | (a & 0x3FF);
    }
  }
  void cartwr(u16 a, u8 d) {
    if (c->mapper == 4) {
      switch (a & 0xE001) {
      case 0x8000:
        msel = d;
        break;
      case 0x8001:
        mr[msel & 7] = d;
        break;
      case 0xA000:
        mmir = d & 1;
        break;
      case 0xC000:
        mlat = d;
        break;
      case 0xC001:
        mrel = true;
        mcnt = 0;
        break;
      case 0xE000:
        mien = false;
        mirq = false;
        break;
      case 0xE001:
        mien = true;
        break;
      }
      return;
    }
    if (c->mapper != 1) return;
    bool consec = (cyc == lastw + 1);
    lastw = cyc;
    if (consec) return;
    if (d & 0x80) {
      sh = 0;
      shn = 0;
      ctl |= 0x0C;
      return;
    }
    sh |= (d & 1) << shn;
    if (++shn == 5) {
      switch ((a >> 13) & 3) {
      case 0:
        ctl = sh;
        break;
      case 1:
        chr0 = sh;
        break;
      case 2:
        chr1 = sh;
        break;
      case 3:
        prgb = sh;
        break;
      }
      sh = 0;
      shn = 0;
    }
  }
  // ---- ppu
  u8 vrd(u16 a) {
    a &= 0x3FFF;
    if (a < 0x2000) return chrrd(a);
    if (a < 0x3F00) return vram[ntm(a)];
    return pal[(a & 0x13) == 0x10 ? a & 0xF : a & 0x1F];
  }
  bool ren() { return mask & 0x18; }
  void incx() {
    if ((v & 31) == 31) {
      v &= ~31;
      v ^= 0x400;
    } else v++;
  }
  void incy() {
    if ((v & 0x7000) != 0x7000) v += 0x1000;
    else {
      v &= ~0x7000;
      int y = (v >> 5) & 31;
      if (y == 29) {
        y = 0;
        v ^= 0x800;
      } else if (y == 31) y = 0;
      else y++;
      v = (v & ~0x3E0) | (y << 5);
    }
  }
  void nmiupd() { nmi_line = (stat & 0x80) && (ctrl & 0x80); }
  void evalspr() { // next line's sprites, done at once at dot 256
    spn2 = 0;
    sp02 = false;
    int h = (ctrl & 0x20) ? 16 : 8;
    for (int i = 0; i < 64; i++) {
      int y = oam[i * 4];
      int d = sl - y;
      if (d >= 0 && d < h) {
        if (spn2 < 8) {
          if (i == 0) sp02 = true;
          memcpy(oam2 + spn2 * 4, oam + i * 4, 4);
          spn2++;
        } else {
          stat |= 0x20;
          break;
        }
      }
    }
  }
  void fetchspr(int i) {
    int h = (ctrl & 0x20) ? 16 : 8;
    if (i < spn2) {
      u8 y = oam2[i * 4], t = oam2[i * 4 + 1], a = oam2[i * 4 + 2];
      int d = sl - y;
      if (a & 0x80) d = h - 1 - d;
      u16 ad;
      if (h == 16) ad = ((t & 1) << 12) | ((t & 0xFE) << 4) | ((d & 8) << 1) | (d & 7);
      else ad = ((ctrl & 8) << 9) | (t << 4) | (d & 7);
      u8 l = chrrd(ad), hh = chrrd(ad + 8);
      if (a & 0x40) {
        l = rev(l);
        hh = rev(hh);
      }
      spl[i] = l;
      sph[i] = hh;
      spa[i] = a;
      spx[i] = oam2[i * 4 + 3];
    }
  }
  static u8 rev(u8 b) {
    b = (b >> 4) | (b << 4);
    b = ((b & 0xCC) >> 2) | ((b & 0x33) << 2);
    return ((b & 0xAA) >> 1) | ((b & 0x55) << 1);
  }
  void ppudot() {
    bool vis = sl < 240, pre = sl == 261;
    if ((vis || pre)) {
      bool r = ren();
      bool need = fb || sp0 || sp02;
      if (need && vis && dot >= 1 && dot <= 256) {
        int px = dot - 1;
        u8 out;
        if (r) {
          u8 bg = 0, bp = 0;
          if ((mask & 8) && (px >= 8 || (mask & 2))) {
            int b = 15 - fx;
            bg = ((bgl >> b) & 1) | (((bgh >> b) & 1) << 1);
            bp = ((atl >> b) & 1) | (((ath >> b) & 1) << 1);
          }
          u8 sc = 0, sa = 0;
          bool z = false;
          if ((mask & 0x10) && (px >= 8 || (mask & 4)))
            for (int i = 0; i < spn; i++) {
              int d = px - spx[i];
              if (d >= 0 && d < 8) {
                u8 q = ((spl[i] >> (7 - d)) & 1) | (((sph[i] >> (7 - d)) & 1) << 1);
                if (q) {
                  sc = q;
                  sa = spa[i];
                  z = (i == 0 && sp0);
                  break;
                }
              }
            }
          if (z && bg && px != 255) stat |= 0x40;
          if (fb) {
            u8 ix;
            if (sc && (!bg || !(sa & 0x20))) ix = 0x10 | ((sa & 3) << 2) | sc;
            else ix = bg ? ((bp << 2) | bg) : 0;
            out = pal[(ix & 0x13) == 0x10 ? ix & 0xF : ix];
            if (mask & 1) out &= 0x30;
            fb[sl * 256 + px] = out;
          }
        } else if (fb) {
          out = pal[(v & 0x3F00) == 0x3F00 ? ((v & 0x13) == 0x10 ? v & 0xF : v & 0x1F) : 0];
          if (mask & 1) out &= 0x30;
          fb[sl * 256 + px] = out;
        }
      }
      if (r) {
        if ((dot >= 1 && dot <= 256) || (dot >= 321 && dot <= 336)) {
          if (!need) {
            if (!(dot & 7)) incx();
          } else {
            bgl <<= 1;
            bgh <<= 1;
            atl <<= 1;
            ath <<= 1;
            switch (dot & 7) {
            case 2:
              nt = vram[ntm(v)];
              break;
            case 4: {
              u8 q = vram[ntm(0x23C0 | (v & 0xC00) | ((v >> 4) & 0x38) | ((v >> 2) & 7))];
              at = (q >> (((v >> 4) & 4) | (v & 2))) & 3;
              break;
            }
            case 6:
              lo = chrrd(((ctrl & 0x10) << 8) | (nt << 4) | ((v >> 12) & 7));
              break;
            case 0:
              hi = chrrd(((ctrl & 0x10) << 8) | (nt << 4) | ((v >> 12) & 7) | 8);
              bgl |= lo;
              bgh |= hi;
              atl |= (at & 1) ? 0xFF : 0;
              ath |= (at & 2) ? 0xFF : 0;
              incx();
              break;
            }
          }
          if (dot == 256) incy();
        }
        if (dot == 260) mclk();
        if (dot == 257) {
          v = (v & ~0x41F) | (t & 0x41F);
          if (vis) evalspr();
          else {
            spn2 = 0;
            sp02 = false;
          }
        }
        if (dot >= 257 && dot <= 320) {
          oamaddr = 0;
          if (((dot - 257) & 7) == 7) {
            int i = (dot - 257) >> 3;
            if (need) fetchspr(i);
            if (i == 7) {
              spn = spn2;
              sp0 = sp02;
            }
          }
        }
        if (pre && dot >= 280 && dot <= 304) v = (v & ~0x7BE0) | (t & 0x7BE0);
      } else if (dot == 320) {
        spn = 0;
        sp0 = false;
      }
      if (pre) {
        if (dot == 1) {
          stat &= 0x1F;
          nmiupd();
        }
        if (dot == 338) skp = odd && r;
        if (dot == 339 && skp) { dot = 340; }
      }
    } else if (sl == 241 && dot == 1) {
      if (!sup) stat |= 0x80;
      sup = false;
      nmiupd();
    }
    if (++dot > 340) {
      dot = 0;
      if (++sl > 261) {
        sl = 0;
        odd = !odd;
      }
      if (sl == 241) frame++;
    }
  }
  u8 ppurd(u16 a) {
    switch (a & 7) {
    case 2: {
      u8 r = (stat & 0xE0) | (pbus & 0x1F);
      if (sl == 241 && dot == 1) sup = true;
      stat &= 0x7F;
      w = false;
      nmiupd();
      pbus = r;
      return r;
    }
    case 4: {
      u8 r = oam[oamaddr];
      if ((oamaddr & 3) == 2) r &= 0xE3;
      pbus = r;
      return r;
    }
    case 7: {
      u8 r;
      u16 A = v & 0x3FFF;
      if (A >= 0x3F00) {
        r = (vrd(A) & ((mask & 1) ? 0x30 : 0x3F)) | (pbus & 0xC0);
        rbuf = vram[ntm(A)];
      } else {
        r = rbuf;
        rbuf = vrd(A);
      }
      vinc();
      pbus = r;
      return r;
    }
    }
    return pbus;
  }
  void vinc() {
    if (ren() && (sl < 240 || sl == 261)) {
      incx();
      incy();
    } else v += (ctrl & 4) ? 32 : 1;
  }
  void ppuwr(u16 a, u8 d) {
    pbus = d;
    switch (a & 7) {
    case 0:
      ctrl = d;
      t = (t & ~0xC00) | ((d & 3) << 10);
      nmiupd();
      break;
    case 1:
      mask = d;
      break;
    case 3:
      oamaddr = d;
      break;
    case 4:
      if (!(ren() && (sl < 240 || sl == 261))) oam[oamaddr++] = d;
      break;
    case 5:
      if (!w) {
        t = (t & ~31) | (d >> 3);
        fx = d & 7;
      } else t = (t & ~0x73E0) | ((d & 7) << 12) | ((d & 0xF8) << 2);
      w = !w;
      break;
    case 6:
      if (!w) t = (t & 0xFF) | ((d & 0x3F) << 8);
      else {
        t = (t & 0xFF00) | d;
        v = t;
      }
      w = !w;
      break;
    case 7: {
      u16 A = v & 0x3FFF;
      if (A < 0x2000) chrwr(A, d);
      else if (A < 0x3F00) vram[ntm(A)] = d;
      else pal[(A & 0x13) == 0x10 ? A & 0xF : A & 0x1F] = d & 0x3F;
      vinc();
      break;
    }
    }
  }
  // ---- apu
  void wrreg(int i, u8 d) {
    if (i < 0x18) r[i] = d;
    switch (i) {
    case 0:
    case 4:
      break;
    case 1:
      swr[0] = true;
      break;
    case 5:
      swr[1] = true;
      break;
    case 2:
      per[0] = (per[0] & 0x700) | d;
      break;
    case 6:
      per[1] = (per[1] & 0x700) | d;
      break;
    case 0xA:
      per[2] = (per[2] & 0x700) | d;
      break;
    case 3:
      per[0] = (per[0] & 0xFF) | ((d & 7) << 8);
      if (en & 1) len[0] = LEN[d >> 3];
      envs[0] = true;
      seq[0] = 0;
      break;
    case 7:
      per[1] = (per[1] & 0xFF) | ((d & 7) << 8);
      if (en & 2) len[1] = LEN[d >> 3];
      envs[1] = true;
      seq[1] = 0;
      break;
    case 0xB:
      per[2] = (per[2] & 0xFF) | ((d & 7) << 8);
      if (en & 4) len[2] = LEN[d >> 3];
      linr = true;
      break;
    case 0xF:
      if (en & 8) len[3] = LEN[d >> 3];
      envs[3] = true;
      break;
    case 0x10:
      if (!(d & 0x80)) dirq = false;
      break;
    case 0x11:
      dout = d & 0x7F;
      break;
    case 0x15:
      en = d & 15;
      for (int k = 0; k < 4; k++)
        if (!(en >> k & 1)) len[k] = 0;
      dirq = false;
      if (d & 16) {
        if (!dlen) {
          daddr = 0xC000 | (r[0x12] << 6);
          dlen = (r[0x13] << 4) | 1;
          if (!dfull) dma_req = true;
        }
      } else dlen = 0;
      break;
    case 0x17:
      fm5 = d & 0x80;
      firqi = d & 0x40;
      if (firqi) firq = false;
      fwr = (cyc & 1) ? 4 : 3;
      break;
    }
  }
  int swt(int k) {
    int d = per[k] >> (r[1 + 4 * k] & 7);
    return (r[1 + 4 * k] & 8) ? per[k] - d - (k == 0 ? 1 : 0) : per[k] + d;
  }
  void quarter() {
    for (int k = 0; k < 4; k++) {
      if (k == 2) continue;
      u8 q = r[k * 4];
      if (envs[k]) {
        envs[k] = false;
        envd[k] = 15;
        envv[k] = q & 15;
      } else if (envv[k]) envv[k]--;
      else {
        envv[k] = q & 15;
        if (envd[k]) envd[k]--;
        else if (q & 0x20) envd[k] = 15;
      }
    }
    if (linr) lin = r[8] & 0x7F;
    else if (lin) lin--;
    if (!(r[8] & 0x80)) linr = false;
  }
  void half() {
    for (int k = 0; k < 4; k++) {
      bool h = (k == 2) ? (r[8] & 0x80) : (r[k * 4] & 0x20);
      if (len[k] && !h) len[k]--;
    }
    for (int k = 0; k < 2; k++) {
      u8 q = r[1 + 4 * k];
      if (!swd[k] && (q & 0x80) && (q & 7) && per[k] >= 8) {
        int t = swt(k);
        if (t < 0x800) per[k] = t < 0 ? 0 : t;
      }
      if (!swd[k] || swr[k]) {
        swd[k] = (q >> 4) & 7;
        swr[k] = false;
      } else swd[k]--;
    }
  }
  void apucyc() {
    if (fwr && --fwr == 0) {
      fcyc = -1;
      if (fm5) {
        quarter();
        half();
      }
    }
    fcyc++;
    if (!fm5) {
      switch (fcyc) {
      case 7457:
        quarter();
        break;
      case 14913:
        quarter();
        half();
        break;
      case 22371:
        quarter();
        break;
      case 29828:
        if (!firqi) firq = true;
        break;
      case 29829:
        quarter();
        half();
        if (!firqi) firq = true;
        break;
      case 29830:
        if (!firqi) firq = true;
        fcyc = 0;
        break;
      }
    } else switch (fcyc) {
      case 7457:
        quarter();
        break;
      case 14913:
        quarter();
        half();
        break;
      case 22371:
        quarter();
        break;
      case 37281:
        quarter();
        half();
        break;
      case 37282:
        fcyc = 0;
        break;
      }
    if (cyc & 1) {
      for (int k = 0; k < 2; k++)
        if (st[k]-- == 0) {
          st[k] = per[k];
          seq[k] = (seq[k] - 1) & 7;
        }
      if (nst-- == 0) {
        nst = NPER[r[0xE] & 15] / 2 - 1;
        u16 b = (nsh ^ (nsh >> ((r[0xE] & 0x80) ? 6 : 1))) & 1;
        nsh = (nsh >> 1) | (b << 14);
      }
    }
    if (st[2]-- == 0) {
      st[2] = per[2];
      if (len[2] && lin) seq[2] = (seq[2] + 1) & 31;
    }
    if (--dt == 0) {
      dt = DPER[r[0x10] & 15];
      if (!dsil) {
        if (dsh & 1) {
          if (dout <= 125) dout += 2;
        } else if (dout >= 2) dout -= 2;
      }
      dsh >>= 1;
      if (--dbits == 0) {
        dbits = 8;
        if (dfull) {
          dsil = false;
          dsh = dbuf;
          dfull = false;
          if (dlen) dma_req = true;
        } else dsil = true;
      }
    }
    if (snd) sample();
  }
  int sq(int k) {
    static const u8 D[4] = {0x02, 0x06, 0x1E, 0xF9};
    if (!len[k] || per[k] < 8 || (!(r[1 + 4 * k] & 8) && swt(k) > 0x7FF)) return 0;
    if (!((D[r[4 * k] >> 6] >> seq[k]) & 1)) return 0;
    return (r[4 * k] & 0x10) ? r[4 * k] & 15 : envd[k];
  }
  void sample() {
    int p1 = sq(0), p2 = sq(1);
    int tr = seq[2] < 16 ? 15 - seq[2] : seq[2] - 16;
    if (per[2] < 2) tr = 7;
    int no = (len[3] && !(nsh & 1)) ? ((r[0xC] & 0x10) ? r[0xC] & 15 : envd[3]) : 0;
    double o = 0;
    if (p1 + p2) o += 95.88 / (8128.0 / (p1 + p2) + 100);
    double q = tr / 8227.0 + no / 12241.0 + dout / 22638.0;
    if (q > 0) o += 159.79 / (1 / q + 100);
    sacc += o;
    sn++;
    sphase += 48000.0 / 1789772.727;
    if (sphase >= 1) {
      sphase -= 1;
      snd->push_back((int16_t)((sacc / sn) * 30000));
      sacc = 0;
      sn = 0;
    }
  }
  // ---- bus
  void endcyc() {
    bool old = nmi_line;
    (void)old;
  }
  // fast: search mode. No picture, no sound; same CPU-visible behaviour (sprite 0 lines are still drawn in full).
  bool fast = false;
  inline void ppuadv(int n) {
    if (fast && !fb) {
      if (sl < 240) {
        if (!ren() || (!sp0 && !sp02)) {
          int e = dot + n;
          if (e <= 256 && dot > 0) {
            dot = e;
            return;
          }
          if (dot > 257 && e <= 340) {
            if (dot <= 260 && e > 260) mclk();
            dot = e;
            if (dot > 320) {
              spn = 0;
              sp0 = false;
            }
            return;
          }
        }
      } else if (sl > 241 && sl < 261 && dot + n <= 340) {
        dot += n;
        return;
      }
    }
    while (n--) ppudot();
  }
  void tick1() { ppuadv(2); } // dots before the access
  void tick2() {
    ppuadv(1);
    if (!fast) apucyc();
    nmi_poll = nmi_pend;
    irq_poll = irq_line;
    static_assert(sizeof(bool) == 1, "");
    if (nmi_line && !nmiprev()) nmi_pend = true;
    pad_nmi = nmi_line;
    irq_line = firq || dirq || mirq;
    cyc++;
  }
  bool pad_nmi = false;
  bool nmiprev() { return pad_nmi; }
  void idle() {
    tick1();
    tick2();
  }
  u8 busrd(u16 a) {
    if (a < 0x2000) return bus = ram[a & 0x7FF];
    if (a < 0x4000) return bus = ppurd(a);
    if (a < 0x4020) {
      if (a == 0x4015) {
        u8 q = 0;
        for (int k = 0; k < 4; k++)
          if (len[k]) q |= 1 << k;
        if (dlen) q |= 16;
        if (firq) q |= 64;
        if (dirq) q |= 128;
        q |= bus & 0x20;
        firq = false;
        return q;
      }
      if (a == 0x4016 || a == 0x4017) {
        int k = a & 1;
        u8 q;
        if (strobe) q = pads[k] & 1;
        else {
          if (lastrd[k] + 1 != cyc || !lastrd[k]) {
            q = psh[k] & 1;
            psh[k] = (psh[k] >> 1) | 0x80;
            hold[k] = q;
          } else q = hold[k];
        }
        lastrd[k] = cyc;
        return bus = (bus & 0xE0) | q;
      }
      return bus;
    }
    if (a >= 0x8000) return bus = *prgp(a);
    if (a >= 0x6000) return bus = wram[a & 0x1FFF];
    return bus;
  }
  u8 hold[2] = {0, 0};
  void dmcdma(u16 a) {
    dma_req = false;
    if (!dlen) return; // halt, dummy, align, get
    tick1();
    busrd(a);
    tick2();
    tick1();
    busrd(a);
    tick2();
    if (cyc & 1) {
      tick1();
      busrd(a);
      tick2();
    }
    tick1();
    dbuf = busrd(daddr);
    dfull = true;
    tick2();
    daddr = daddr == 0xFFFF ? 0x8000 : daddr + 1;
    if (--dlen == 0) {
      if (r[0x10] & 0x40) {
        daddr = 0xC000 | (r[0x12] << 6);
        dlen = (r[0x13] << 4) | 1;
      } else if (r[0x10] & 0x80) dirq = true;
    }
  }
  u8 rd(u16 a) {
    if (dma_req) dmcdma(a);
    tick1();
    u8 q = busrd(a);
    tick2();
    return q;
  }
  void wr(u16 a, u8 d) {
    tick1();
    bus = d;
    if (onwrite) onwrite(this, a, d, wu);
    if (a < 0x2000) ram[a & 0x7FF] = d;
    else if (a < 0x4000) ppuwr(a, d);
    else if (a < 0x4020) {
      if (a == 0x4014) {
        tick2();
        oamdma(d);
        return;
      }
      if (a == 0x4016) {
        if (strobe && !(d & 1)) {
          if (onlatch) onlatch(this, lu);
          latches++;
          psh[0] = pads[0];
          psh[1] = pads[1];
        }
        strobe = d & 1;
      } else wrreg(a & 0x1F, d);
    } else if (a >= 0x8000) cartwr(a, d);
    else if (a >= 0x6000) wram[a & 0x1FFF] = d;
    tick2();
  }
  void oamdma(u8 pg) {
    idle();
    if (cyc & 1) idle();
    for (int i = 0; i < 256; i++) {
      if (dma_req && dlen) {
        dma_req = false; // steal two cycles
        tick1();
        dbuf = busrd(daddr);
        dfull = true;
        tick2();
        daddr = daddr == 0xFFFF ? 0x8000 : daddr + 1;
        if (--dlen == 0) {
          if (r[0x10] & 0x40) {
            daddr = 0xC000 | (r[0x12] << 6);
            dlen = (r[0x13] << 4) | 1;
          } else if (r[0x10] & 0x80) dirq = true;
        }
        idle();
      }
      tick1();
      u8 q = busrd((pg << 8) | i);
      tick2();
      tick1();
      bus = q;
      pbus = q;
      oam[oamaddr++] = q;
      tick2();
    }
  }
  // ---- cpu
  void nz(u8 q) { p = (p & ~0x82) | (q & 0x80) | (q ? 0 : 2); }
  void push(u8 d) {
    wr(0x100 | s, d);
    s--;
  }
  u8 pull() {
    s++;
    return rd(0x100 | s);
  }
  void cmp(u8 q, u8 m) {
    int d = q - m;
    p = (p & ~1) | (d >= 0);
    nz(d);
  }
  void adc(u8 m) {
    int d = a + m + (p & 1);
    p = (p & ~0x41) | (d > 255) | (((~(a ^ m) & (a ^ d)) & 0x80) >> 1);
    a = d;
    nz(a);
  }
  void sbc(u8 m) { adc(~m); }
  void intr(u16 vec, bool brk) {
    push(pc >> 8);
    push(pc);
    u8 f = (p & ~0x10) | 0x20 | (brk ? 0x10 : 0);
    u16 v2 = vec;
    wr(0x100 | s, f);
    s--;
    if (nmi_pend && vec == 0xFFFE) {
      v2 = 0xFFFA;
      nmi_pend = false;
    }
    if (vec == 0xFFFA) nmi_pend = false;
    p |= 4;
    pc = rd(v2);
    pc |= rd(v2 + 1) << 8;
    nmi_poll = false;
  }
  u8 f8() { return rd(pc++); }
  u16 a_zp() { return f8(); }
  u16 a_zpi(u8 i) {
    u8 b = f8();
    rd(b);
    return (u8)(b + i);
  }
  u16 a_abs() {
    u16 l = f8();
    return l | (f8() << 8);
  }
  u16 a_absi(u8 i, bool w_) {
    u16 l = f8();
    u16 h = f8() << 8;
    u16 e = (h | l) + i;
    if (w_ || ((e ^ h) & 0xFF00)) rd(h | ((l + i) & 0xFF));
    hb = h >> 8;
    return e;
  }
  u16 a_ix() {
    u8 b = f8();
    rd(b);
    b += x;
    u16 l = rd(b);
    return l | (rd((u8)(b + 1)) << 8);
  }
  u16 a_iy(bool w_) {
    u8 b = f8();
    u16 l = rd(b);
    u16 h = rd((u8)(b + 1)) << 8;
    u16 e = (h | l) + y;
    if (w_ || ((e ^ h) & 0xFF00)) rd(h | ((l + y) & 0xFF));
    hb = h >> 8;
    return e;
  }
  u8 hb;
  template <class F> void rmw(u16 e, F f) {
    u8 q = rd(e);
    wr(e, q);
    q = f(q);
    wr(e, q);
    last = q;
  }
  u8 last;
  u8 asl(u8 q) {
    p = (p & ~1) | (q >> 7);
    q <<= 1;
    nz(q);
    return q;
  }
  u8 lsr(u8 q) {
    p = (p & ~1) | (q & 1);
    q >>= 1;
    nz(q);
    return q;
  }
  u8 rol(u8 q) {
    u8 cc = p & 1;
    p = (p & ~1) | (q >> 7);
    q = (q << 1) | cc;
    nz(q);
    return q;
  }
  u8 ror(u8 q) {
    u8 cc = p & 1;
    p = (p & ~1) | (q & 1);
    q = (q >> 1) | (cc << 7);
    nz(q);
    return q;
  }
  void br(bool t) {
    s8 d = f8();
    if (!t) return;
    bool np = nmi_poll, ip = irq_poll;
    rd(pc);
    u16 n = pc + d;
    if ((n ^ pc) & 0xFF00) {
      rd((pc & 0xFF00) | (n & 0xFF));
    } else {
      nmi_poll = np;
      irq_poll = ip;
    }
    pc = n;
  }
  u16 rmwaddr(int op) {
    switch (op & 0x1C) {
    case 0x04:
      return a_zp();
    case 0x0C:
      return a_abs();
    case 0x14:
      return a_zpi(x);
    case 0x1C:
      return a_absi(x, true);
    case 0x18:
      return a_absi(y, true);
    case 0x00:
      return a_ix();
    default:
      return a_iy(true);
    }
  }
  u8 rdm(int op) { // operand for group 01 style reads
    switch (op & 0x1C) {
    case 0x00:
      return rd(a_ix());
    case 0x04:
      return rd(a_zp());
    case 0x08:
      return f8();
    case 0x0C:
      return rd(a_abs());
    case 0x10:
      return rd(a_iy(false));
    case 0x14:
      return rd(a_zpi(x));
    case 0x18:
      return rd(a_absi(y, false));
    default:
      return rd(a_absi(x, false));
    }
  }
  void step() {
    if (jam) {
      idle();
      return;
    }
    if (nmi_poll || (irq_poll && !irqmask)) {
      bool n = nmi_poll;
      rd(pc);
      rd(pc);
      intr(n ? 0xFFFA : 0xFFFE, false);
      irqmask = true;
      return;
    }
    instr++;
    bool im = p & 4;
    int op = f8();
    exec(op);
    // CLI/SEI/PLP take effect one instruction late
    irqmask = (op == 0x58 || op == 0x78 || op == 0x28) ? im : (p & 4);
  }
  bool irqmask = true;
  void exec(int op) {
    switch (op) {
    case 0x00:
      f8();
      intr(0xFFFE, true);
      break;
    case 0x20: {
      u16 l = f8();
      rd(0x100 | s);
      push(pc >> 8);
      push(pc);
      l |= rd(pc) << 8;
      pc = l;
      break;
    }
    case 0x40:
      rd(pc);
      rd(0x100 | s);
      p = (pull() & ~0x10) | 0x20;
      pc = pull();
      pc |= pull() << 8;
      break;
    case 0x60:
      rd(pc);
      rd(0x100 | s);
      pc = pull();
      pc |= pull() << 8;
      rd(pc);
      pc++;
      break;
    case 0x4C:
      pc = a_abs();
      break;
    case 0x6C: {
      u16 q = a_abs();
      u16 l = rd(q);
      pc = l | (rd((q & 0xFF00) | ((q + 1) & 0xFF)) << 8);
      break;
    }
    case 0x08:
      rd(pc);
      push(p | 0x30);
      break;
    case 0x28:
      rd(pc);
      rd(0x100 | s);
      p = (pull() & ~0x10) | 0x20;
      break;
    case 0x48:
      rd(pc);
      push(a);
      break;
    case 0x68:
      rd(pc);
      rd(0x100 | s);
      a = pull();
      nz(a);
      break;
    case 0x10:
      br(!(p & 0x80));
      break;
    case 0x30:
      br(p & 0x80);
      break;
    case 0x50:
      br(!(p & 0x40));
      break;
    case 0x70:
      br(p & 0x40);
      break;
    case 0x90:
      br(!(p & 1));
      break;
    case 0xB0:
      br(p & 1);
      break;
    case 0xD0:
      br(!(p & 2));
      break;
    case 0xF0:
      br(p & 2);
      break;
    case 0x18:
      rd(pc);
      p &= ~1;
      break;
    case 0x38:
      rd(pc);
      p |= 1;
      break;
    case 0x58:
      rd(pc);
      p &= ~4;
      break;
    case 0x78:
      rd(pc);
      p |= 4;
      break;
    case 0xB8:
      rd(pc);
      p &= ~0x40;
      break;
    case 0xD8:
      rd(pc);
      p &= ~8;
      break;
    case 0xF8:
      rd(pc);
      p |= 8;
      break;
    case 0x88:
      rd(pc);
      nz(--y);
      break;
    case 0xCA:
      rd(pc);
      nz(--x);
      break;
    case 0xC8:
      rd(pc);
      nz(++y);
      break;
    case 0xE8:
      rd(pc);
      nz(++x);
      break;
    case 0xA8:
      rd(pc);
      y = a;
      nz(y);
      break;
    case 0xAA:
      rd(pc);
      x = a;
      nz(x);
      break;
    case 0x98:
      rd(pc);
      a = y;
      nz(a);
      break;
    case 0x8A:
      rd(pc);
      a = x;
      nz(a);
      break;
    case 0x9A:
      rd(pc);
      s = x;
      break;
    case 0xBA:
      rd(pc);
      x = s;
      nz(x);
      break;
    case 0xEA:
    case 0x1A:
    case 0x3A:
    case 0x5A:
    case 0x7A:
    case 0xDA:
    case 0xFA:
      rd(pc);
      break;
    case 0x80:
    case 0x82:
    case 0x89:
    case 0xC2:
    case 0xE2:
      f8();
      break;
    case 0x04:
    case 0x44:
    case 0x64:
      rd(a_zp());
      break;
    case 0x0C:
      rd(a_abs());
      break;
    case 0x14:
    case 0x34:
    case 0x54:
    case 0x74:
    case 0xD4:
    case 0xF4:
      rd(a_zpi(x));
      break;
    case 0x1C:
    case 0x3C:
    case 0x5C:
    case 0x7C:
    case 0xDC:
    case 0xFC:
      rd(a_absi(x, false));
      break;
    case 0x0A:
      rd(pc);
      a = asl(a);
      break;
    case 0x2A:
      rd(pc);
      a = rol(a);
      break;
    case 0x4A:
      rd(pc);
      a = lsr(a);
      break;
    case 0x6A:
      rd(pc);
      a = ror(a);
      break;
    case 0x24:
    case 0x2C: {
      u8 q = rd(op == 0x24 ? a_zp() : a_abs());
      p = (p & ~0xC2) | (q & 0xC0) | ((q & a) ? 0 : 2);
      break;
    }
    // stores
    case 0x81:
      wr(a_ix(), a);
      break;
    case 0x85:
      wr(a_zp(), a);
      break;
    case 0x8D:
      wr(a_abs(), a);
      break;
    case 0x91:
      wr(a_iy(true), a);
      break;
    case 0x95:
      wr(a_zpi(x), a);
      break;
    case 0x99:
      wr(a_absi(y, true), a);
      break;
    case 0x9D:
      wr(a_absi(x, true), a);
      break;
    case 0x84:
      wr(a_zp(), y);
      break;
    case 0x8C:
      wr(a_abs(), y);
      break;
    case 0x94:
      wr(a_zpi(x), y);
      break;
    case 0x86:
      wr(a_zp(), x);
      break;
    case 0x8E:
      wr(a_abs(), x);
      break;
    case 0x96:
      wr(a_zpi(y), x);
      break;
    case 0x83:
      wr(a_ix(), a & x);
      break;
    case 0x87:
      wr(a_zp(), a & x);
      break;
    case 0x8F:
      wr(a_abs(), a & x);
      break;
    case 0x97:
      wr(a_zpi(y), a & x);
      break;
    case 0x9C: {
      u16 e = a_absi(x, true);
      u8 q = y & (hb + 1);
      if ((e >> 8) != hb) e = (e & 0xFF) | (q << 8);
      wr(e, q);
      break;
    }
    case 0x9E: {
      u16 e = a_absi(y, true);
      u8 q = x & (hb + 1);
      if ((e >> 8) != hb) e = (e & 0xFF) | (q << 8);
      wr(e, q);
      break;
    }
    case 0x9F: {
      u16 e = a_absi(y, true);
      u8 q = a & x & (hb + 1);
      if ((e >> 8) != hb) e = (e & 0xFF) | (q << 8);
      wr(e, q);
      break;
    }
    case 0x93: {
      u16 e = a_iy(true);
      u8 q = a & x & (hb + 1);
      if ((e >> 8) != hb) e = (e & 0xFF) | (q << 8);
      wr(e, q);
      break;
    }
    case 0x9B: {
      u16 e = a_absi(y, true);
      s = a & x;
      u8 q = s & (hb + 1);
      if ((e >> 8) != hb) e = (e & 0xFF) | (q << 8);
      wr(e, q);
      break;
    }
    // loads
    case 0xA0:
      y = f8();
      nz(y);
      break;
    case 0xA4:
      y = rd(a_zp());
      nz(y);
      break;
    case 0xAC:
      y = rd(a_abs());
      nz(y);
      break;
    case 0xB4:
      y = rd(a_zpi(x));
      nz(y);
      break;
    case 0xBC:
      y = rd(a_absi(x, false));
      nz(y);
      break;
    case 0xA2:
      x = f8();
      nz(x);
      break;
    case 0xA6:
      x = rd(a_zp());
      nz(x);
      break;
    case 0xAE:
      x = rd(a_abs());
      nz(x);
      break;
    case 0xB6:
      x = rd(a_zpi(y));
      nz(x);
      break;
    case 0xBE:
      x = rd(a_absi(y, false));
      nz(x);
      break;
    case 0xC0:
      cmp(y, f8());
      break;
    case 0xC4:
      cmp(y, rd(a_zp()));
      break;
    case 0xCC:
      cmp(y, rd(a_abs()));
      break;
    case 0xE0:
      cmp(x, f8());
      break;
    case 0xE4:
      cmp(x, rd(a_zp()));
      break;
    case 0xEC:
      cmp(x, rd(a_abs()));
      break;
    case 0xA3:
      a = x = rd(a_ix());
      nz(a);
      break;
    case 0xA7:
      a = x = rd(a_zp());
      nz(a);
      break;
    case 0xAF:
      a = x = rd(a_abs());
      nz(a);
      break;
    case 0xB3:
      a = x = rd(a_iy(false));
      nz(a);
      break;
    case 0xB7:
      a = x = rd(a_zpi(y));
      nz(a);
      break;
    case 0xBF:
      a = x = rd(a_absi(y, false));
      nz(a);
      break;
    case 0xAB:
      a = x = f8();
      nz(a);
      break;
    case 0xBB:
      a = x = s = (rd(a_absi(y, false)) & s);
      nz(a);
      break;
    case 0x0B:
    case 0x2B:
      a &= f8();
      nz(a);
      p = (p & ~1) | (a >> 7);
      break;
    case 0x4B:
      a &= f8();
      a = lsr(a);
      break;
    case 0x6B: {
      a &= f8();
      u8 cc = p & 1;
      a = (a >> 1) | (cc << 7);
      nz(a);
      p = (p & ~0x41) | ((a >> 6) & 1) | ((a ^ (a << 1)) & 0x40);
      break;
    }
    case 0xCB: {
      u8 m = f8();
      int d = (a & x) - m;
      p = (p & ~1) | (d >= 0);
      x = d;
      nz(x);
      break;
    }
    case 0x8B:
      a = (a | 0xEE) & x & f8();
      nz(a);
      break;
    case 0xEB:
      sbc(f8());
      break;
    default:
      if (op == 0x9D) break;
      switch (op & 3) {
      case 1: {
        u8 m = rdm(op);
        switch (op >> 5) {
        case 0:
          a |= m;
          nz(a);
          break;
        case 1:
          a &= m;
          nz(a);
          break;
        case 2:
          a ^= m;
          nz(a);
          break;
        case 3:
          adc(m);
          break;
        case 5:
          a = m;
          nz(a);
          break;
        case 6:
          cmp(a, m);
          break;
        case 7:
          sbc(m);
          break;
        }
        break;
      }
      case 2:
        if ((op & 0x1F) == 0x12 || (op & 0x1F) == 0x02) {
          jam = true;
          pc--;
          break;
        }
        {
          u16 e = rmwaddr(op);
          switch (op >> 5) {
          case 0:
            rmw(e, [&](u8 q) { return asl(q); });
            break;
          case 1:
            rmw(e, [&](u8 q) { return rol(q); });
            break;
          case 2:
            rmw(e, [&](u8 q) { return lsr(q); });
            break;
          case 3:
            rmw(e, [&](u8 q) { return ror(q); });
            break;
          case 6:
            rmw(e, [&](u8 q) {
              q--;
              nz(q);
              return q;
            });
            break;
          case 7:
            rmw(e, [&](u8 q) {
              q++;
              nz(q);
              return q;
            });
            break;
          }
          break;
        }
      case 3: {
        u16 e;
        switch (op & 0x1C) {
        case 0x00:
          e = a_ix();
          break;
        case 0x04:
          e = a_zp();
          break;
        case 0x0C:
          e = a_abs();
          break;
        case 0x10:
          e = a_iy(true);
          break;
        case 0x14:
          e = a_zpi(x);
          break;
        case 0x18:
          e = a_absi(y, true);
          break;
        case 0x1C:
          e = a_absi(x, true);
          break;
        default:
          jam = true;
          return;
        }
        switch (op >> 5) {
        case 0:
          rmw(e, [&](u8 q) { return asl(q); });
          a |= last;
          nz(a);
          break;
        case 1:
          rmw(e, [&](u8 q) { return rol(q); });
          a &= last;
          nz(a);
          break;
        case 2:
          rmw(e, [&](u8 q) { return lsr(q); });
          a ^= last;
          nz(a);
          break;
        case 3:
          rmw(e, [&](u8 q) { return ror(q); });
          adc(last);
          break;
        case 6:
          rmw(e, [&](u8 q) { return (u8)(q - 1); });
          cmp(a, last);
          break;
        case 7:
          rmw(e, [&](u8 q) { return (u8)(q + 1); });
          sbc(last);
          break;
        }
        break;
      }
      }
    }
  }
  void runframe() {
    u64 f = frame;
    while (frame == f) step();
  }
};
