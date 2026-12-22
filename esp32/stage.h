#pragma once
#ifdef LIL_AMOLED
#include <stdint.h>
namespace stage {
enum Command { None,
               Previous,
               Next,
               Pin,
               Recall,
               Link,
               Picker };
Command take();
void packet(int d, const uint8_t* m, unsigned n);
void service();
void audition();
void checkEngines(char*, int);
void status(char* buf, int n);
}  // namespace stage
#endif
