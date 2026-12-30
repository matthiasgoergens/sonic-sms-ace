#include "sms.h"
static u8 szp[256], sz[256];
static bool tinit = [] {
  for (int i = 0; i < 256; i++) {
    int p = 0;
    for (int k = 0; k < 8; k++) p ^= i >> k & 1;
    sz[i] = (i & (SF | XF | YF)) | (i ? 0 : ZF);
    szp[i] = sz[i] | (p ? 0 : PF);
  }
  return true;
}();
#define A s.af.b.h
#define F s.af.b.l
#define B s.bc.b.h
#define C s.bc.b.l
#define D s.de.b.h
#define E s.de.b.l
#define H s.hl.b.h
#define L s.hl.b.l
#define BC s.bc.w
#define DE s.de.w
#define HL s.hl.w
#define WZ s.wz.w
#define FETCH() (rd(s.pc++))
#define PUSH(v)                                                                                                                  \
  do {                                                                                                                           \
    u16 _v = (v);                                                                                                                \
    s.sp--;                                                                                                                      \
    wr(s.sp, _v >> 8);                                                                                                           \
    s.sp--;                                                                                                                      \
    wr(s.sp, _v & 255);                                                                                                          \
  } while (0)
#define POP(x)                                                                                                                   \
  do {                                                                                                                           \
    x = rd(s.sp) | rd((u16)(s.sp + 1)) << 8;                                                                                     \
    s.sp += 2;                                                                                                                   \
  } while (0)
static const u8 cyc_main[256] = {
    4, 10, 7,  6,  4,  4,  7, 4,  4, 11, 7,  6, 4,  4,  7, 4,  8, 10, 7,  6,  4,  4,  7,  4,  12, 11, 7,  6,  4,  4, 7, 4,
    7, 10, 16, 6,  4,  4,  7, 4,  7, 11, 16, 6, 4,  4,  7, 4,  7, 10, 13, 6,  11, 11, 10, 4,  7,  11, 13, 6,  4,  4, 7, 4,
    4, 4,  4,  4,  4,  4,  7, 4,  4, 4,  4,  4, 4,  4,  7, 4,  4, 4,  4,  4,  4,  4,  7,  4,  4,  4,  4,  4,  4,  4, 7, 4,
    4, 4,  4,  4,  4,  4,  7, 4,  4, 4,  4,  4, 4,  4,  7, 4,  7, 7,  7,  7,  7,  7,  4,  7,  4,  4,  4,  4,  4,  4, 7, 4,
    4, 4,  4,  4,  4,  4,  7, 4,  4, 4,  4,  4, 4,  4,  7, 4,  4, 4,  4,  4,  4,  4,  7,  4,  4,  4,  4,  4,  4,  4, 7, 4,
    4, 4,  4,  4,  4,  4,  7, 4,  4, 4,  4,  4, 4,  4,  7, 4,  4, 4,  4,  4,  4,  4,  7,  4,  4,  4,  4,  4,  4,  4, 7, 4,
    5, 10, 10, 10, 10, 11, 7, 11, 5, 10, 10, 0, 10, 17, 7, 11, 5, 10, 10, 11, 10, 11, 7,  11, 5,  4,  10, 11, 10, 0, 7, 11,
    5, 10, 10, 19, 10, 11, 7, 11, 5, 4,  10, 4, 10, 0,  7, 11, 5, 10, 10, 4,  10, 11, 7,  11, 5,  6,  10, 4,  10, 0, 7, 11};
int SMS::step() {
  int c;
  bool ed = s.ei_delay;
  s.ei_delay = 0;
  if (s.nmi_pend && !ed) {
    s.nmi_pend = 0;
    s.iff1 = 0;
    if (s.halted) {
      s.halted = 0;
      s.pc++;
    }
    PUSH(s.pc);
    s.pc = 0x66;
    WZ = 0x66;
    s.r++;
    c = 11;
  } else if (s.iff1 && !ed && !flat && intline()) {
    s.iff1 = s.iff2 = 0;
    if (s.halted) {
      s.halted = 0;
      s.pc++;
    }
    PUSH(s.pc);
    s.pc = 0x38;
    WZ = 0x38;
    s.r++;
    c = 13;
  } else {
    s.lastpc = s.pc;
    c = exec();
  }
  if (flat) s.cyc += c;
  else tick(c);
  return c;
}
int SMS::exec() {
  u8 op = FETCH();
  s.r++;
  int c = 0;
  RP *ip = &s.hl;
  bool pfx = false;
  while (op == 0xDD || op == 0xFD) {
    ip = op == 0xDD ? &s.ix : &s.iy;
    pfx = true;
    c += 4;
    op = FETCH();
    s.r++;
  }
  auto ea = [&]() -> u16 {
    if (!pfx) return HL;
    s8 d = (s8)FETCH();
    c += 8;
    WZ = ip->w + d;
    return WZ;
  };
  auto get = [&](int i) -> u8 {
    switch (i) {
    case 0:
      return B;
    case 1:
      return C;
    case 2:
      return D;
    case 3:
      return E;
    case 4:
      return ip->b.h;
    case 5:
      return ip->b.l;
    case 7:
      return A;
    }
    return 0;
  };
  auto set = [&](int i, u8 v) {
    switch (i) {
    case 0:
      B = v;
      break;
    case 1:
      C = v;
      break;
    case 2:
      D = v;
      break;
    case 3:
      E = v;
      break;
    case 4:
      ip->b.h = v;
      break;
    case 5:
      ip->b.l = v;
      break;
    case 7:
      A = v;
      break;
    }
  };
  auto geth = [&](int i) -> u8 {
    switch (i) {
    case 4:
      return H;
    case 5:
      return L;
    default:
      return get(i);
    }
  };
  auto seth = [&](int i, u8 v) {
    if (i == 4) H = v;
    else if (i == 5) L = v;
    else set(i, v);
  };
  auto cond = [&](int y) -> bool {
    static const u8 m[4] = {ZF, CF, PF, SF};
    return ((F & m[y >> 1]) != 0) == (y & 1);
  };
  auto alu = [&](int y, u8 v) {
    u8 a = A;
    unsigned r;
    switch (y) {
    case 0:
    case 1: {
      unsigned k = y == 1 ? (F & CF) : 0;
      r = a + v + k;
      F = sz[r & 255] | (r >> 8 & 1) | ((a ^ v ^ r) & HF) | (((a ^ ~v) & (a ^ r) & 0x80) ? PF : 0);
      A = r;
      break;
    }
    case 2:
    case 3: {
      unsigned k = y == 3 ? (F & CF) : 0;
      r = a - v - k;
      F = sz[r & 255] | (r >> 8 & 1) | NF | ((a ^ v ^ r) & HF) | (((a ^ v) & (a ^ r) & 0x80) ? PF : 0);
      A = r;
      break;
    }
    case 4:
      A &= v;
      F = szp[A] | HF;
      break;
    case 5:
      A ^= v;
      F = szp[A];
      break;
    case 6:
      A |= v;
      F = szp[A];
      break;
    case 7: {
      r = a - v;
      F = (sz[r & 255] & ~(XF | YF)) | (v & (XF | YF)) | (r >> 8 & 1) | NF | ((a ^ v ^ r) & HF) |
          (((a ^ v) & (a ^ r) & 0x80) ? PF : 0);
      break;
    }
    }
  };
  auto inc8 = [&](u8 v) -> u8 {
    u8 r = v + 1;
    F = (F & CF) | sz[r] | ((r & 15) == 0 ? HF : 0) | (r == 0x80 ? PF : 0);
    return r;
  };
  auto dec8 = [&](u8 v) -> u8 {
    u8 r = v - 1;
    F = (F & CF) | sz[r] | NF | ((v & 15) == 0 ? HF : 0) | (v == 0x80 ? PF : 0);
    return r;
  };
  auto add16 = [&](u16 a, u16 b) -> u16 {
    u32 r = a + b;
    WZ = a + 1;
    F = (F & (SF | ZF | PF)) | ((r >> 8) & (XF | YF)) | (r >> 16 & 1) | ((a ^ b ^ r) >> 8 & HF);
    return r;
  };
  auto rot = [&](int y, u8 v) -> u8 {
    u8 r, k;
    switch (y) {
    case 0:
      k = v >> 7;
      r = v << 1 | k;
      break;
    case 1:
      k = v & 1;
      r = v >> 1 | k << 7;
      break;
    case 2:
      k = v >> 7;
      r = v << 1 | (F & 1);
      break;
    case 3:
      k = v & 1;
      r = v >> 1 | (F & 1) << 7;
      break;
    case 4:
      k = v >> 7;
      r = v << 1;
      break;
    case 5:
      k = v & 1;
      r = (v >> 1) | (v & 0x80);
      break;
    case 6:
      k = v >> 7;
      r = v << 1 | 1;
      break;
    default:
      k = v & 1;
      r = v >> 1;
    }
    F = szp[r] | k;
    return r;
  };
  if (op == 0xCB) {
    if (pfx) {
      s8 d = (s8)FETCH();
      u8 o = FETCH();
      u16 a = ip->w + d;
      WZ = a;
      u8 v = rd(a);
      int x = o >> 6, y = o >> 3 & 7, z = o & 7;
      c += 4; // c so far 4 per prefix; total 23/20
      if (x == 1) {
        u8 t = v & (1 << y);
        F = (F & CF) | HF | (t ? (t & SF) : (ZF | PF)) | ((a >> 8) & (XF | YF));
        return c + 12;
      }
      u8 r = x == 0 ? rot(y, v) : x == 2 ? v & ~(1 << y) : v | (1 << y);
      wr(a, r);
      if (z != 6) seth(z, r);
      return c + 15;
    }
    u8 o = FETCH();
    s.r++;
    int x = o >> 6, y = o >> 3 & 7, z = o & 7;
    u8 v = z == 6 ? rd(HL) : get(z);
    if (x == 1) {
      u8 t = v & (1 << y);
      u8 xy = z == 6 ? (WZ >> 8) : v;
      F = (F & CF) | HF | (t ? (t & SF) : (ZF | PF)) | (xy & (XF | YF));
      return z == 6 ? 12 : 8;
    }
    u8 r = x == 0 ? rot(y, v) : x == 2 ? v & ~(1 << y) : v | (1 << y);
    if (z == 6) {
      wr(HL, r);
      return 15;
    }
    set(z, r);
    return 8;
  }
  if (op == 0xED) {
    u8 o = FETCH();
    s.r++;
    int y = o >> 3 & 7, z = o & 7, p = y >> 1;
    u16 *rp[4] = {&BC, &DE, &HL, &s.sp};
    ip = &s.hl;
    pfx = false;
    if ((o >> 6) == 1) switch (z) {
      case 0: {
        u8 v = in(C);
        WZ = BC + 1;
        if (y != 6) set(y, v);
        F = (F & CF) | szp[v];
        return c + 12;
      }
      case 1:
        out(C, y == 6 ? 0 : get(y));
        WZ = BC + 1;
        return c + 12;
      case 2: {
        u16 a = HL, b = *rp[p];
        u32 k = F & CF, r;
        WZ = a + 1;
        if (y & 1) {
          r = a + b + k;
          F = ((r >> 8) & (SF | XF | YF)) | ((u16)r ? 0 : ZF) | (r >> 16 & 1) | ((a ^ b ^ r) >> 8 & HF) |
              (((a ^ ~b) & (a ^ r) & 0x8000) ? PF : 0);
        } else {
          r = a - b - k;
          F = ((r >> 8) & (SF | XF | YF)) | ((u16)r ? 0 : ZF) | (r >> 16 & 1) | NF | ((a ^ b ^ r) >> 8 & HF) |
              (((a ^ b) & (a ^ r) & 0x8000) ? PF : 0);
        }
        HL = r;
        return c + 15;
      }
      case 3: {
        u16 a = FETCH();
        a |= FETCH() << 8;
        WZ = a + 1;
        if (y & 1) *rp[p] = rd16(a);
        else wr16(a, *rp[p]);
        return c + 20;
      }
      case 4: {
        u8 v = A;
        A = 0;
        alu(2, v);
        return c + 8;
      }
      case 5:
        POP(s.pc);
        WZ = s.pc;
        s.iff1 = s.iff2;
        return c + 14;
      case 6: {
        static const u8 m[8] = {0, 0, 1, 2, 0, 0, 1, 2};
        s.im = m[y];
        return c + 8;
      }
      case 7:
        switch (y) {
        case 0:
          s.i = A;
          return c + 9;
        case 1:
          s.r = A;
          s.r7 = A & 0x80;
          return c + 9;
        case 2:
          A = s.i;
          F = (F & CF) | sz[A] | (s.iff2 ? PF : 0);
          return c + 9;
        case 3:
          A = (s.r & 0x7f) | s.r7;
          F = (F & CF) | sz[A] | (s.iff2 ? PF : 0);
          return c + 9;
        case 4: {
          u8 v = rd(HL);
          WZ = HL + 1;
          wr(HL, v >> 4 | A << 4);
          A = (A & 0xf0) | (v & 15);
          F = (F & CF) | szp[A];
          return c + 18;
        }
        case 5: {
          u8 v = rd(HL);
          WZ = HL + 1;
          wr(HL, v << 4 | (A & 15));
          A = (A & 0xf0) | (v >> 4);
          F = (F & CF) | szp[A];
          return c + 18;
        }
        default:
          return c + 8;
        }
      }
    if ((o >> 6) == 2 && z < 4 && y >= 4) {
      int d = (y & 1) ? -1 : 1;
      bool rep = y >= 6;
      switch (z) {
      case 0: {
        u8 v = rd(HL);
        wr(DE, v);
        HL += d;
        DE += d;
        BC--;
        u8 n = A + v;
        F = (F & (SF | ZF | CF)) | (n & XF) | ((n & 2) ? YF : 0) | (BC ? PF : 0);
        if (rep && BC) {
          s.pc -= 2;
          WZ = s.pc + 1;
          return c + 21;
        }
        return c + 16;
      }
      case 1: {
        u8 v = rd(HL), r = A - v;
        HL += d;
        BC--;
        WZ += d;
        u8 h = (A ^ v ^ r) & HF;
        u8 n = r - (h ? 1 : 0);
        F = (F & CF) | (sz[r] & (SF | ZF)) | h | NF | (n & XF) | ((n & 2) ? YF : 0) | (BC ? PF : 0);
        if (rep && BC && r) {
          s.pc -= 2;
          WZ = s.pc + 1;
          return c + 21;
        }
        return c + 16;
      }
      case 2: {
        u8 v = in(C);
        WZ = BC + d;
        wr(HL, v);
        HL += d;
        B--;
        unsigned k = v + (u8)(C + d);
        F = sz[B] | (v & 0x80 ? NF : 0) | (k > 255 ? HF | CF : 0) | (szp[(k & 7) ^ B] & PF);
        if (rep && B) {
          s.pc -= 2;
          return c + 21;
        }
        return c + 16;
      }
      case 3: {
        u8 v = rd(HL);
        B--;
        WZ = BC + d;
        out(C, v);
        HL += d;
        unsigned k = v + L;
        F = sz[B] | (v & 0x80 ? NF : 0) | (k > 255 ? HF | CF : 0) | (szp[(k & 7) ^ B] & PF);
        if (rep && B) {
          s.pc -= 2;
          return c + 21;
        }
        return c + 16;
      }
      }
    }
    return c + 8;
  }
  c += cyc_main[op];
  int x = op >> 6, y = op >> 3 & 7, z = op & 7, p = y >> 1, q = y & 1;
  u16 *rp[4] = {&BC, &DE, &ip->w, &s.sp};
  auto imm16 = [&]() -> u16 {
    u16 a = FETCH();
    return a | FETCH() << 8;
  };
  switch (x) {
  case 0:
    switch (z) {
    case 0:
      if (y == 0) break;
      if (y == 1) {
        u16 t = s.af.w;
        s.af.w = s.af2;
        s.af2 = t;
        break;
      }
      {
        s8 d = (s8)FETCH();
        bool t = y == 3 || (y == 2 ? --B != 0 : cond(y - 4));
        if (t) {
          s.pc += d;
          WZ = s.pc;
          if (y != 3) c += 5;
        }
      }
      break;
    case 1:
      if (q) ip->w = add16(ip->w, *rp[p]);
      else *rp[p] = imm16();
      break;
    case 2:
      switch (y) {
      case 0:
        wr(BC, A);
        WZ = (A << 8) | ((BC + 1) & 255);
        break;
      case 1:
        A = rd(BC);
        WZ = BC + 1;
        break;
      case 2:
        wr(DE, A);
        WZ = (A << 8) | ((DE + 1) & 255);
        break;
      case 3:
        A = rd(DE);
        WZ = DE + 1;
        break;
      case 4: {
        u16 a = imm16();
        wr16(a, ip->w);
        WZ = a + 1;
        break;
      }
      case 5: {
        u16 a = imm16();
        ip->w = rd16(a);
        WZ = a + 1;
        break;
      }
      case 6: {
        u16 a = imm16();
        wr(a, A);
        WZ = (A << 8) | ((a + 1) & 255);
        break;
      }
      case 7: {
        u16 a = imm16();
        A = rd(a);
        WZ = a + 1;
        break;
      }
      }
      break;
    case 3:
      if (q) --*rp[p];
      else ++*rp[p];
      break;
    case 4:
      if (y == 6) {
        u16 a = ea();
        wr(a, inc8(rd(a)));
      } else set(y, inc8(get(y)));
      break;
    case 5:
      if (y == 6) {
        u16 a = ea();
        wr(a, dec8(rd(a)));
      } else set(y, dec8(get(y)));
      break;
    case 6:
      if (y == 6) {
        if (pfx) {
          s8 d = (s8)FETCH();
          u8 v = FETCH();
          WZ = ip->w + d;
          wr(WZ, v);
          c += 5;
        } else wr(HL, FETCH());
      } else set(y, FETCH());
      break;
    case 7:
      switch (y) {
      case 0:
        A = A << 1 | A >> 7;
        F = (F & (SF | ZF | PF)) | (A & (XF | YF | CF));
        break;
      case 1: {
        u8 k = A & 1;
        A = A >> 1 | k << 7;
        F = (F & (SF | ZF | PF)) | (A & (XF | YF)) | k;
        break;
      }
      case 2: {
        u8 k = A >> 7;
        A = A << 1 | (F & 1);
        F = (F & (SF | ZF | PF)) | (A & (XF | YF)) | k;
        break;
      }
      case 3: {
        u8 k = A & 1;
        A = A >> 1 | (F & 1) << 7;
        F = (F & (SF | ZF | PF)) | (A & (XF | YF)) | k;
        break;
      }
      case 4: {
        u8 a = A, d = 0, k = F & CF;
        if ((F & HF) || (a & 15) > 9) d = 6;
        if (k || a > 0x99) {
          d |= 0x60;
          k = 1;
        }
        u8 r = (F & NF) ? a - d : a + d;
        F = (F & NF) | szp[r] | k | ((a ^ r) & HF);
        A = r;
        break;
      }
      case 5:
        A = ~A;
        F = (F & (SF | ZF | PF | CF)) | HF | NF | (A & (XF | YF));
        break;
      case 6:
        F = (F & (SF | ZF | PF)) | CF | (A & (XF | YF));
        break;
      case 7:
        F = (F & (SF | ZF | PF)) | ((F & CF) ? HF : CF) | (A & (XF | YF));
        break;
      }
      break;
    }
    break;
  case 1:
    if (op == 0x76) {
      s.halted = 1;
      s.pc--;
      break;
    }
    if (y == 6) {
      u16 a = ea();
      wr(a, geth(z));
    } else if (z == 6) {
      u16 a = ea();
      seth(y, rd(a));
    } else set(y, get(z));
    break;
  case 2:
    if (z == 6) alu(y, rd(ea()));
    else alu(y, get(z));
    break;
  case 3:
    switch (z) {
    case 0:
      if (cond(y)) {
        POP(s.pc);
        WZ = s.pc;
        c += 6;
      }
      break;
    case 1:
      if (!q) {
        u16 v;
        POP(v);
        if (p == 3) s.af.w = v;
        else *rp[p] = v;
      } else switch (p) {
        case 0:
          POP(s.pc);
          WZ = s.pc;
          break;
        case 1: {
          u16 t;
          t = BC;
          BC = s.bc2;
          s.bc2 = t;
          t = DE;
          DE = s.de2;
          s.de2 = t;
          t = HL;
          HL = s.hl2;
          s.hl2 = t;
          break;
        }
        case 2:
          s.pc = ip->w;
          break;
        case 3:
          s.sp = ip->w;
          break;
        }
      break;
    case 2: {
      u16 a = imm16();
      WZ = a;
      if (cond(y)) s.pc = a;
      break;
    }
    case 3:
      switch (y) {
      case 0:
        s.pc = imm16();
        WZ = s.pc;
        break;
      case 2: {
        u8 n = FETCH();
        out(n, A);
        WZ = (A << 8) | ((n + 1) & 255);
        break;
      }
      case 3: {
        u8 n = FETCH();
        WZ = ((A << 8) | n) + 1;
        A = in(n);
        break;
      }
      case 4: {
        u16 t = rd16(s.sp);
        wr16(s.sp, ip->w);
        ip->w = t;
        WZ = t;
        break;
      }
      case 5: {
        u16 t = DE;
        DE = HL;
        HL = t;
        break;
      }
      case 6:
        s.iff1 = s.iff2 = 0;
        break;
      case 7:
        s.iff1 = s.iff2 = 1;
        s.ei_delay = 1;
        break;
      }
      break;
    case 4: {
      u16 a = imm16();
      WZ = a;
      if (cond(y)) {
        PUSH(s.pc);
        s.pc = a;
        c += 7;
      }
      break;
    }
    case 5:
      if (!q) {
        u16 v = p == 3 ? s.af.w : *rp[p];
        PUSH(v);
      } else {
        u16 a = imm16();
        PUSH(s.pc);
        s.pc = a;
        WZ = a;
      }
      break;
    case 6:
      alu(y, FETCH());
      break;
    case 7:
      PUSH(s.pc);
      s.pc = y * 8;
      WZ = s.pc;
      break;
    }
    break;
  }
  return c;
}
