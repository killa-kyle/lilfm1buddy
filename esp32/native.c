#ifdef LIL_AMOLED
#include "native.h"

#include <stdlib.h>
#include <string.h>

#include "chop/tests/engine/brk_synth.h"
#include "choppah/engine/brk_context.h"
#include "dub/app/engine/params.h"
#include "dub/app/engine/voices.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#define reserve(n) heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#else
#define reserve(n) calloc(1, n)
#endif

static brk_break_t breaks[8];
static brk_engine_context_t* chop;
static int patch[6], owners[16], dubowner[8];
static int16_t params[P_NIDS];
static int tail[6], held[6][16];
int native_count(int t) { return t == 3 ? fel_count() : t == 5 ? (int)brk_synth_count()
                                                               : 3; }
const char* native_name(int t, int p) { return t == 3 ? fel_name(p) : t == 4 ? "DUBWISE"
                                                                             : "CHOPPAH"; }
const char* native_patch(int t, int p) {
  const char* dub[] = {"BASS", "LEAD", "DRUM KIT"};
  return t == 3 ? fel_patch(p) : t == 4 ? dub[p]
                                        : brk_synth_name(p);
}
void native_select(int t, int p) {
  patch[t] = p;
  tail[t] = 0;
  memset(held[t], -1, sizeof held[t]);
  if (t == 3)
    fel_select(p);
  if (t == 4)
    voices_panic();
  if (t == 5) {
    brk_engine_context_reset(chop);
    brk_set_break_ctx(chop, &breaks[p]);
    brk_tempo_ctx(chop, 120.f);
    brk_snap_ctx(chop, 0.f);
    brk_play_ctx(chop, 0);
    memset(owners, -1, sizeof owners);
  }
}
void native_clear(int t) { native_select(t, patch[t]); }
int native_begin(void) {
  if (brk_synth_count() > 8)
    return 0;
  size_t bytes = brk_engine_context_size();
  void* mem = reserve(bytes);
  if (!mem || !(chop = brk_engine_context_init(mem, bytes)))
    return 0;
  for (unsigned i = 0; i < brk_synth_count(); i++) {
    int16_t* pcm = reserve(brk_synth_style_len(i, 22050) * sizeof(int16_t));
    if (!pcm)
      return 0;
    brk_synth_style(pcm, 22050, i, &breaks[i]);
  }
  for (int i = 0; i < P_NIDS; i++) params[i] = param_def(i);
  voices_init();
  voices_start();
  voices_config(params, 0);
  for (int t = 3; t < 6; t++) native_select(t, 0);
  return 1;
}
void native_note(int t, int key, int vel) {
  int n = key & 127;
  if (vel) {
    int slot = n % 16;
    for (int i = 0; i < 16; i++)
      if (held[t][i] == key || held[t][i] < 0) {
        slot = i;
        break;
      }
    held[t][slot] = key;
    tail[t] = 44100 * 2;
  } else
    for (int i = 0; i < 16; i++)
      if (held[t][i] == key)
        held[t][i] = -1;
  if (t == 3)
    fel_note(key, vel);
  if (t == 4) {
    int c = patch[t] == 0 ? CH_BASS : patch[t] == 1 ? CH_LEAD
                                                    : n % 3;
    if (vel) {
      dubowner[c] = key;
      voice_trig(c, c == CH_HATS ? 42 : n, vel);
    } else if (dubowner[c] == key)
      voice_release(c, n);
  }
  if (t == 5) {
    int i = (n + 4) % 16;
    if (vel || owners[i] == key) {
      owners[i] = vel ? key : -1;
      brk_key_vel_ctx(chop, i, !!vel, vel);
    }
  }
}
void native_render(int32_t* mix) {
  float buf[32];
  if (tail[3])
    fel_render(mix);
  if (tail[4]) {
    for (int c = 0; c < 8; c++) {
      if (c != CH_BASS && c != CH_LEAD && c > CH_HATS)
        continue;
      if (voice_render(c, buf, 32))
        for (int i = 0; i < 32; i++) mix[i] += (int)(buf[i] * 6900.f);
    }
  }
  if (tail[5]) {
    brk_engine_context_render(chop, buf, 32);
    for (int i = 0; i < 32; i++) mix[i] += (int)(buf[i] * 12500.f);
  }
  for (int t = 3; t < 6; t++)
    if (tail[t] > 0) {
      int i = 0;
      while (i < 16 && held[t][i] < 0) i++;
      if (i == 16)
        tail[t] = tail[t] > 32 ? tail[t] - 32 : 0;
    }
}
#endif
