#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "native.h"
int main(void) {
  assert(native_begin());
  int total = 0, quiet = 0;
  for (int t = 3; t < 6; t++) {
    for (int p = 0; p < native_count(t); p++) {
      native_select(t, p);
      int peak = 0;
      for (int k = 60; k < 64; k++) {
        native_note(t, k, 105);
        for (int j = 0; j < 200; j++) {
          int32_t mix[32] = {0};
          native_render(mix);
          for (int i = 0; i < 32; i++)
            if (abs(mix[i]) > peak)
              peak = abs(mix[i]);
        }
        native_note(t, k, 0);
      }
      total++;
      printf("%s %s %d\n", native_name(t, p), native_patch(t, p), peak);
      if (!peak)
        quiet++;
      native_clear(t);
    }
  }
  printf("%d patches, %d silent\n", total, quiet);
  assert(total==45);
  native_select(3,0);
  native_note(3,60,100);
  int held=0;
  for(int j=0;j<10000;j++){
    int32_t mix[32]={0};
    native_render(mix);
    if(j>9900 && mix[0])held=1;
  }
  assert(held);
  for(int t=3;t<6;t++){
    native_clear(t);
    native_note(t,60,100);
  }
  for(int i=0;i<256;i++){
    int32_t mix[32]={0};
    native_render(mix);
  }
  for(int t=3;t<6;t++)native_clear(t);
  int32_t mix[32]={0};
  native_render(mix);
  for(int i=0;i<32;i++)assert(!mix[i]);
  return quiet != 0;
}
