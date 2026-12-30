// The Master System's sound chip, for the video's sound track: 48 kHz, 16 bit, mono.
#pragma once
#include <vector>
#include <cstdint>
struct Psg {
  int per[4] = {1, 1, 1, 16}, cnt[4] = {0}, vol[4] = {15, 15, 15, 15}, pol[4] = {1, 1, 1, 1}, nr = 0, lat = 0;
  uint32_t sh = 0x8000;
  uint64_t t = 0;
  double acc = 0, ph = 0;
  int an = 0;
  std::vector<int16_t> o;
  void run(uint64_t cyc) {
    while (t < cyc) {
      t += 16;
      for (int i = 0; i < 3; i++)
        if (--cnt[i] <= 0) {
          cnt[i] = per[i] ? per[i] : 1;
          pol[i] = per[i] < 6 ? 1 : !pol[i];
        }
      int np = (nr & 3) == 3 ? per[2] : 16 << (nr & 3);
      if (--cnt[3] <= 0) {
        cnt[3] = np ? np : 1;
        pol[3] = !pol[3];
        if (pol[3]) sh = sh >> 1 | ((nr & 4) ? ((sh ^ sh >> 3) & 1) : (sh & 1)) << 15;
      }
      static const double V[16] = {1, .794, .631, .501, .398, .316, .251, .2, .158, .126, .1, .079, .063, .05, .04, 0};
      double s = ((sh & 1) ? 1 : -1) * V[vol[3]];
      for (int i = 0; i < 3; i++) s += (pol[i] ? 1 : -1) * V[vol[i]];
      acc += s;
      an++;
      ph += 48000.0 * 16 / 3579545;
      if (ph >= 1) {
        ph -= 1;
        o.push_back((int16_t)(acc / an * 6500));
        acc = 0;
        an = 0;
      }
    }
  }
  void write(uint8_t v) {
    if (v & 0x80) lat = v >> 4 & 7;
    if (lat & 1) vol[lat >> 1] = v & 15;
    else if (lat == 6) nr = v & 7, sh = 0x8000;
    else if (v & 0x80) per[lat >> 1] = (per[lat >> 1] & 0x3f0) | (v & 15);
    else per[lat >> 1] = (per[lat >> 1] & 15) | (v & 63) << 4;
  }
};
