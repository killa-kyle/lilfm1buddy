#pragma once
#ifdef LIL_RLCD
#include <stdint.h>
namespace live {
struct Screen {
  char title[24], patch[24], detail[40], hint[40];
};
Screen screen();
bool tick();
bool linkRequested();
void received(int d, const uint8_t* m, uint32_t n);
void installed(const char* file);
}  // namespace live
#endif
