// The whole show: Sonic with the run from power-on, the loader, then the curtain and the SMB3 pictures through the controller.
// Builds the controller stream, plays it in our core, compares every picture with the wanted one, and can write a video.
//
// usage: show sonic.sms run.txt player.bin pictures.cap pictures.fb smb3-chr.bin out-folder [video]
// out-folder gets stream.bin (one byte per controller read), marks.bin (reads after which each picture is complete),
// pictures.bin (the wanted pictures), pictures.log, and with "video" also video.mp4 (needs ffmpeg) and sound.raw.
#include <string>
#include "../core/common.h"
#include "curtain.h"
#include "psg.h"

static Psg psg;

// every byte of the stream as the sum of two controller states without opposite directions
static vector<u8> pairs(const vector<u8> &d) {
  static u8 a[256], b[256];
  auto ok = [](int s) { return (s & 3) && (s & 12) && (s & 0xC0); };
  for (int t = 0; t < 256; t++)
    for (int x = 255; x >= 0; x--)
      if (ok(x) && ok((t - x) & 255)) {
        a[t] = x;
        b[t] = t - x;
        break;
      }
  vector<u8> o;
  for (u8 t : d) {
    o.push_back(a[t]);
    o.push_back(b[t]);
  }
  return o;
}

static bool reads_pad(SMS &e) {
  u8 op = e.rd(e.s.pc), o1 = e.rd(e.s.pc + 1);
  if (op == 0xDB) return (o1 & 0xC1) == 0xC0;
  return op == 0xED && ((o1 & 0xE7) == 0xA2 || (o1 & 0xC7) == 0x40) && (e.s.bc.b.l & 0xC1) == 0xC0;
}

int main(int c, char **v) {
  if (c < 8) {
    puts("usage: show sonic.sms run.txt player.bin pictures.cap pictures.fb smb3-chr.bin out-folder [video]");
    return 1;
  }
  auto rom = loadf(v[1]), stream = loadf(v[3]), caps = loadf(v[4]), fb = loadf(v[5]), chr = loadf(v[6]);
  std::string out = std::string(v[7]) + "/";
  bool video = c > 8;
  const size_t PX = 256 * 192, N = caps.size() / sizeof(Cap3), boot = stream.size();
  if (!N || fb.size() < N * PX || chr.size() != 131072 || !boot) {
    puts("input files missing or too short");
    return 1;
  }
  const Cap3 *cap = (const Cap3 *)caps.data();

  int level = -1, loops = 0; // a run without the header line sets nothing by hand
  vector<std::pair<u8, u8>> in;
  {
    FILE *h = fopen(v[2], "r");
    if (!h) return 1;
    char ln[200];
    unsigned p, z;
    while (fgets(ln, 200, h))
      if (sscanf(ln, "# level %x %x", &level, &loops) != 2 && sscanf(ln, "%x %u", &p, &z) == 2) in.push_back({(u8)p, (u8)z});
    fclose(h);
  }

  static SMS e;
  e.init(rom.data(), rom.size());
  e.on_psg = [](SMS &q, u8 b) {
    psg.run(q.s.cyc);
    psg.write(b);
  };
  FILE *vid = nullptr;
  if (video)
    vid = popen(
        ("ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgb24 -s 256x192 -r 59.9227 -i - -vf scale=1024:768:flags=neighbor "
         "-c:v libx264 -crf 16 -preset veryfast -pix_fmt yuv420p '" +
         out + "picture.mp4'")
            .c_str(),
        "w");
  FILE *log = fopen((out + "pictures.log").c_str(), "w");
  if (!log) {
    puts("no output folder");
    return 1;
  }

  static State take;       // the console at the takeover: the picture the curtain falls over
  vector<size_t> marks;    // stream bytes after which each picture is complete
  vector<vector<u8>> want; // the wanted pictures, in Master System colours
  size_t pos = 0, done = 0, curtain = 0;
  long shown = -1, checked = 0, wrong[2] = {0, 0}, pixels = 0;
  bool started = false, run = false;
  static u8 img[PX * 3];
  u32 f0 = 0;

  auto build = [&] { // the player has just asked for its first byte
    Conv3 k(chr.data());
    k.pictures(cap, N);
    static u8 rgb[PX * 3];
    static SMS t;
    t.s = take;
    t.render(rgb);
    Intro I(take, fb.data(), k.out, k.marks, rgb);
    for (int q = 0; q < 4; q++) I.vol[q] = psg.vol[q];
    I.repair(e.s);
    I.run(10, 800);
    size_t a = k.marks.size();
    prep(k, cap, N, 900);
    curtain = k.marks.size();
    for (size_t i = a; i < curtain; i++) I.ref.push_back(I.ref.back());
    for (size_t i = 0; i < N; i++) {
      k.frame(cap + i, (int)(N - 1 - i), 500);
      vector<u8> f(PX);
      vector<u8> nes(fb.begin() + i * PX, fb.begin() + (i + 1) * PX);
      k.mend(cap[i], nes.data());
      for (size_t q = 0; q < PX; q++) f[q] = smscol(nes[q]);
      I.ref.push_back(f);
    }
    auto en = pairs(k.out);
    stream.insert(stream.end(), en.begin(), en.end());
    marks = k.marks;
    want = I.ref;
    printf("curtain %zu pictures, SMB3 %zu pictures, %zu bytes for the player, %zu controller reads\n", curtain, N, k.out.size(),
           stream.size());
    FILE *o = fopen((out + "stream.bin").c_str(), "wb");
    fwrite(stream.data(), 1, stream.size(), o);
    fclose(o);
    o = fopen((out + "marks.bin").c_str(), "wb");
    for (size_t q : marks) {
      u32 w = boot + q * 2;
      fwrite(&w, 4, 1, o);
    }
    fclose(o);
    o = fopen((out + "pictures.bin").c_str(), "wb");
    for (auto &r : want) fwrite(r.data(), 1, PX, o);
    fclose(o);
  };

  bool end = false;
  for (size_t i = 0; !end; i++) {
    if (!run) {
      if (i > in.size() + 50) {
        puts("the run did not take over the game");
        return 1;
      }
      e.s.pdc = i < in.size() ? in[i].first : 0xff;
      e.s.pause = i < in.size() ? in[i].second : 0;
    }
    for (u32 fr = e.s.frame; e.s.frame == fr;) {
      if (e.s.pc == 0x1CED && !started && level >= 0) {
        R(e, 0xD23E) = level;
        R(e, 0xD223) = loops;
        started = true;
      } // only for a run that starts right in Labyrinth
      if (!run && e.s.pc == 0xEDA0 && e.s.lastpc == 0x450A) {
        run = true;
        f0 = e.s.frame;
        take = e.s;
        printf("takeover in frame %u\n", f0);
      }
      if (run && reads_pad(e)) {
        if (pos == boot && marks.empty()) build();
        if (pos >= stream.size()) {
          end = true;
          break;
        }
        static u8 one[1024];
        memset(one, stream[pos++], sizeof one);
        e.stream = one;
      }
      int line = e.s.line;
      e.step();
      if (e.s.line != line && line < 192) e.render(img, line, line + 1);
    }
    if (end) break;
    if (vid) fwrite(img, 1, sizeof img, vid);
    if (marks.empty()) continue;
    size_t bytes = (pos - boot) / 2;
    while (done < marks.size() && marks[done] <= bytes) done++;
    if (shown >=
        0) { // the picture just drawn; the last byte can come just before or just after the blank, so its neighbours count too
      long best = 1L << 40, which = 0;
      for (long m : {shown, shown - 1, shown + 1, shown - 2}) {
        if (m < 0 || m >= (long)want.size()) continue;
        long d = 0;
        for (size_t q = 0; q < PX; q++)
          d += (img[q * 3] / 85 | img[q * 3 + 1] / 85 << 2 | img[q * 3 + 2] / 85 << 4) != want[m][q];
        if (d < best) best = d, which = m;
      }
      checked++;
      pixels += best;
      if (best) wrong[which >= (long)curtain]++;
      fprintf(log, "frame %u picture %ld wrong pixels %ld\n", e.s.frame, which, best);
    }
    shown = done;
  }
  fclose(log);
  if (vid) {
    pclose(vid);
    psg.run(e.s.cyc);
    FILE *o = fopen((out + "sound.raw").c_str(), "wb");
    fwrite(psg.o.data(), 2, psg.o.size(), o);
    fclose(o);
    if (system(("ffmpeg -y -loglevel error -i '" + out + "picture.mp4' -f s16le -ar 48000 -ac 1 -i '" + out +
                "sound.raw' -c:v copy -c:a aac -b:a 128k -shortest "
                "-movflags +faststart '" +
                out + "video.mp4'")
                   .c_str()))
      puts("ffmpeg failed");
  }
  printf("console frames after the takeover %u, pictures checked %ld, not exact: curtain %ld, SMB3 %ld (pixels %ld)\n",
         e.s.frame - f0, checked, wrong[0], wrong[1], pixels);
  return wrong[0] ? 2 : 0;
}
