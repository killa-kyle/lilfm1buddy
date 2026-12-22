#pragma once
#include <stdint.h>

#include <cmath>

// One audio task owns all voices. The hardware patch bank is independent.
struct Synth {
  enum { Rate = 44100,
         Voices = 6 };
  struct Voice {
    unsigned phase, step;
    float level, peak, filter;
    int key;
    bool release;
  };
  Voice voice[Voices]{};
  int engine = 0, patch = 0;
  float sine[1024];
  unsigned steps[128];
  Synth() {
    for (int i = 0; i < 1024; i++) sine[i] = sinf(i * 6.28318531f / 1024);
    for (int i = 0; i < 128; i++) steps[i] = unsigned(440.f * powf(2.f, (i - 69) / 12.f) * (4294967296.f / float(Rate)));
  }
  void panic() {
    for (auto& v : voice) v = {};
  }
  void note(int key, int velocity) {
    int n = key & 127;
    Voice* slot = &voice[0];
    for (auto& v : voice) {
      if (v.step && v.key == key) {
        slot = &v;
        break;
      }
      if (!v.step || v.level < slot->level)
        slot = &v;
    }
    if (!velocity) {
      if (slot->key == key)
        slot->release = true;
      return;
    }
    *slot = {0, steps[n], 0, velocity / 127.f, 0, key, false};
  }
  int16_t next() {
    float mix = 0;
    for (auto& v : voice) {
      if (!v.step)
        continue;
      v.level += (v.release ? -v.level : v.peak - v.level) * (v.release ? 0.0012f : 0.008f);
      if (v.release && v.level < 0.0004f) {
        v = {};
        continue;
      }
      unsigned p = v.phase;
      v.phase += v.step;
      float x = sine[p >> 22];
      if (engine == 0) {  // two-operator phase modulation
        float mod = sine[(p * (2 + patch)) >> 22];
        int delta = int(mod * (100 + patch * 110) * v.level);
        x = sine[((p >> 22) + delta) & 1023];
      } else if (engine == 1) {  // additive organ
        x = .58f * x + .28f * sine[(p * (2 + patch)) >> 22] + .14f * sine[(p * (4 + patch)) >> 22];
      } else {  // low-pass saw, square or triangle
        float ramp = (p >> 16) / 32768.f - 1;
        float wave = patch == 0 ? ramp : patch == 1 ? (ramp < 0 ? -1.f : 1.f)
                                                    : 2 * fabsf(ramp) - 1;
        v.filter += (wave - v.filter) * (.085f + .19f * v.level);
        x = v.filter;
      }
      mix += x * v.level;
    }
    return int16_t(mix * 4800);
  }
};
