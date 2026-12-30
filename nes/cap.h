#pragma once
#include <cstdint>
struct Cap3 {
  uint8_t nt[2][1024], pal[32], oam[256];
  uint16_t X, Y;
  uint8_t bank[8], on, left, h16, mir, sprhi, bghi;
  uint16_t tone[3];
  uint8_t vol[4], noise;
};
