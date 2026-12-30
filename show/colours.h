// The nearest of the Master System's 64 colours for every NES colour, chosen by perceived distance (Lab), with a few set by hand.
#pragma once
#include <cstdint>
inline uint8_t smscol(uint8_t n) {
  static const uint8_t T[64] = {21, 16, 33, 33, 17, 17, 1,  1,  5,  4,  4,  4,  20, 0,  0,  0,  42, 37, 53, 49, 34, 18,
                                2,  6,  5,  4,  4,  4,  20, 0,  0,  0,  63, 57, 37, 54, 55, 39, 23, 27, 10, 9,  8,  24,
                                41, 21, 0,  0,  63, 58, 58, 58, 59, 43, 43, 47, 26, 46, 46, 46, 62, 42, 0,  0};
  return T[n & 63];
}
