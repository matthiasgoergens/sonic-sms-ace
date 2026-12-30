// The same run in Gearsystem, with the pad set per controller read and the pause interrupt at the same instruction as in our core.
// Then plays the whole show and compares each picture with the wanted one.
// usage: pictures sonic.sms per-read.txt stream.bin out-loops.txt head-start marks.bin pictures.bin
#include "gearsystem.h"
#include <vector>
#include <cstdio>
#include <map>
#include <string>
struct Ev {
  int n, pc, k;
};
int main(int c, char **v) {
  int lev = -1, off = 0;
  std::vector<int> r;
  std::vector<Ev> N;
  FILE *f = fopen(v[2], "r");
  char ln[100];
  while (fgets(ln, 100, f)) {
    unsigned a, b, d;
    if (sscanf(ln, "L %x %x", &a, &b) == 2) lev = a, off = b;
    else if (sscanf(ln, "R %x", &a) == 1) r.push_back(a);
    else if (sscanf(ln, "N %u %x %u", &a, &b, &d) == 3) N.push_back({(int)a, (int)b, (int)d});
  }
  fclose(f);
  std::vector<int> pay;
  f = fopen(v[3], "rb");
  int ch;
  while ((ch = fgetc(f)) != EOF) pay.push_back(ch);
  fclose(f);
  FILE *g = fopen(v[4], "w");
  std::vector<unsigned> marks;
  f = fopen(v[6], "rb");
  unsigned w;
  while (fread(&w, 4, 1, f) == 1) marks.push_back(w);
  fclose(f);
  std::vector<u8> fbs(marks.size() * 49152ul);
  f = fopen(v[7], "rb");
  if (!fread(fbs.data(), 1, fbs.size(), f)) return 1;
  fclose(f);
  size_t mi = 0;
  long chk = 0, wrong = 0, px = 0;
  GearsystemCore k;
  k.Init(GS_PIXEL_RGBA8888);
  if (!k.LoadROM(v[1])) {
    puts("load failed");
    return 1;
  }
  k.Pause(false);
  static u8 fb[4 * 1024 * 1024];
  static s16 sb[65536];
  int sc = 0;
  auto *p = k.GetProcessor()->GetState();
  Memory *m = k.GetMemory();
  bool in = false;
  size_t n = 0, ni = 0, pi = 0;
  GearsystemCore::GS_Debug_Run d = {true, false, false, false};
  unsigned long long steps = 0;
  {
    int adv = atoi(v[5]);
    Video *V = k.GetVideo();
    while (adv > 0) {
      int s = adv > 4 ? 4 : adv;
      V->Tick(s);
      adv -= s;
    }
  }
  p->IX->SetValue(0); // the first frame interrupt comes before the game sets IY, so its power-on value matters: 0 as in our core
  p->IY->SetValue(0);
  u16 last = 0xffff;
  std::map<int, int> occ;
  const GS_Keys key[6] = {Key_Up, Key_Down, Key_Left, Key_Right, Key_1, Key_2};
  auto set = [&](int b) {
    for (int i = 0; i < 6; i++) {
      if (b >> i & 1) k.KeyReleased(Joypad_1, key[i]);
      else k.KeyPressed(Joypad_1, key[i]);
    }
    for (int i = 0; i < 2; i++) {
      if (b >> (6 + i) & 1) k.KeyReleased(Joypad_2, key[i]);
      else k.KeyPressed(Joypad_2, key[i]);
    }
  };
  bool ram = false;
  long rs = 0;
  while (steps++ < 2000000000ull) {
    u16 pc = p->PC->GetValue();
    if (pc == 0x1CED && !in && lev >= 0) {
      m->Write(0xD23E, lev);
      m->Write(0xD223, off);
      in = true;
    }
    if (pc == 0x05A7 && last != pc) {
      if (n >= r.size() && !ram) break;
      if (!ram) set(r[n] | 0xC0);
      n++;
      occ.clear();
    }
    if (pc == 0x4A23 && last != pc) {
      unsigned h = 0;
      for (int q = 0xD200; q < 0xDC00; q++) h = h * 31 + m->DebugRetrieve(q);
      fprintf(g, "%d %02X %08X\n", (int)n, m->DebugRetrieve(0xD223), h);
    }
    if (pc == 0x91EB && last != pc && m->DebugRetrieve(0x91EB) == 0) printf("HIT after read %d\n", (int)n);
    occ[pc]++;
    if (ni < N.size() && (int)n == N[ni].n && pc == N[ni].pc && occ[pc] == N[ni].k) {
      k.KeyPressed(Joypad_1, Key_Start);
      k.KeyReleased(Joypad_1, Key_Start);
      ni++;
      printf("pause interrupt after read %d at %04X\n", (int)n, pc);
    }
    if (pc >= 0xC000 && !ram) {
      ram = true;
      printf("RAM %04X from %04X after read %d, sprites", pc, last, (int)n);
      for (int i = 0; i < 6; i++) printf(" %02X", m->DebugRetrieve(0xD000 + i));
      puts("");
    }
    if (ram) {
      if (pi >= pay.size() + 4) break;
      int op = m->DebugRetrieve(pc), o1 = m->DebugRetrieve(pc + 1);
      int port = -1;
      if (op == 0xDB) port = o1;
      else if (op == 0xED && ((o1 & 0xE7) == 0xA2 || (o1 & 0xC7) == 0x40)) port = p->BC->GetLow();
      if (port >= 0 && (port & 0xC1) == 0xC0) {
        set(pi < pay.size() ? pay[pi] : 0xff);
        pi++;
        if (mi < marks.size() && pi > marks[mi]) {
          const u16 *vf = k.GetVideo()->GetFrameBuffer();
          long bad = 0;
          for (int q = 0; q < 256 * 192; q++)
            if ((vf[q] & 0x3f) != (fbs[mi * 49152ul + q] & 63)) bad++;
          chk++;
          if (bad) wrong++, px += bad;
          if (bad && wrong < 40) printf("picture %zu differs in %ld\n", mi, bad);
          mi++;
        }
      }
    }
    last = pc;
    k.RunToVBlank(fb, sb, &sc, &d, false);
  }
  printf("pictures checked %ld, not exact %ld, pixels %ld\n", chk, wrong, px);
  printf("reads %zu of %zu, loader bytes %zu, steps %llu\n", n, r.size(), pi, steps);
  fclose(g);
}
