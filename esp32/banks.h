#pragma once
#include "native.h"
namespace stage {
constexpr int Tracks = 6;
inline int encode(int track, int preset) { return track * 128 + preset; }
inline const char* engineName(int b) {
  static const char* names[] = {"FM", "ORGAN", "FILTER"};
  int t = b / 128;
  if (t == 3)
    return "FELUCCA";
  return t < 3 ? names[t] : native_name(t, b % 128);
}
inline const char* patchName(int b) {
  static const char* names[] = {"GLASS", "WIRE", "CHIME", "REED", "PIPE", "GOSPEL", "SAW", "PULSE", "TRIANGLE"};
  return b / 128 < 3 ? names[b / 128 * 3 + b % 128] : native_patch(b / 128, b % 128);
}
}  // namespace stage
