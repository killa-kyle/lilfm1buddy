#ifdef LIL_AMOLED
#include "native.h"
// Use the official standalone host's track, retrigger, envelope and engine definitions.
#define main fe_reference_main
#include "fel/tests/fe_host.c"
#undef main

static const engine_t* selected;
static int owner[NVOICE], level[NVOICE];
static const engine_t* locate(int* p) {
  for (unsigned i = 0; i < sizeof ENGS / sizeof ENGS[0]; i++) {
    if (*p < ENGS[i].e->npresets)
      return ENGS[i].e;
    *p -= ENGS[i].e->npresets;
  }
  *p = 0;
  return ENGS[0].e;
}
int fel_count(void) {
  int n = 0;
  for (unsigned i = 0; i < sizeof ENGS / sizeof ENGS[0]; i++) n += ENGS[i].e->npresets;
  return n;
}
const char* fel_name(int p) { return locate(&p)->name; }
const char* fel_patch(int p) {
  const engine_t* e = locate(&p);
  return e->presets[p].name;
}
static int mono;
void fel_select(int p) {
  selected = locate(&p);
  const preset_t* pr = &selected->presets[p];
  mono = pr->mono;
  memset(trk, 0, sizeof trk);
  memset(level, 0, sizeof level);
  for (int i = 0; i < 8; i++) trk->p[P_E0 + i] = pr->e[i];
  trk->p[P_ATK] = pr->env[0];
  trk->p[P_REL] = pr->env[3];
}
void fel_note(int key, int vel) {
  int slot = 0;
  for (int i = 0; i < (mono ? 1 : 3); i++) {
    voice_t* v = &trk->v[i];
    if (v->active && owner[i] == key) {
      slot = i;
      break;
    }
    if (!v->active || v->age < trk->v[slot].age)
      slot = i;
  }
  voice_t* v = &trk->v[slot];
  if (!vel) {
    if (v->active && owner[slot] == key) {
      v->gate = 0;
      v->stage = 3;
    }
    return;
  }
  owner[slot] = key;
  voice_on(trk, selected, v, key & 127, 0);
  v->vel = vel;
}
void fel_render(int32_t* mix) {
  int32_t out[CTL] = {0};
  if (selected->block)
    selected->block(trk);
  for (int k = 0; k < 3; k++) {
    voice_t* v = &trk->v[k];
    if (!v->active)
      continue;
    int a = env_tick(v);
    if (selected->amp)
      a = selected->amp(trk, v, a);
    if (!v->active) {
      level[k] = 0;
      continue;
    }
    vmod_t m = {0};
    m.pitch16 = v->pitch16;
    m.inc = pitch_inc(v->pitch16);
    m.amp0 = level[k];
    level[k] = m.amp1 = (a * v->vel) >> 7;
    m.envq15 = a;
    m.shape = 64 << 8;
    selected->render(trk, v, out, CTL, &m);
  }
  if (selected->post)
    selected->post(trk, out, CTL);
  for (int i = 0; i < CTL; i++) mix[i] += out[i] / 4;
}
#endif
