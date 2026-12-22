#include <cassert>
#include <set>

#include "../esp32/voice.h"
int main() {
  Synth s;
  std::set<unsigned> signatures;
  for (int e = 0; e < 3; e++)
    for (int p = 0; p < 3; p++) {
      s.engine = e;
      s.patch = p;
      assert(s.next() == 0);
      s.note(69, 110);
      s.note(60, 95);
      unsigned h = 0;
      for (int i = 0; i < 4096; i++) h = h * 31 + s.next();
      assert(h && signatures.insert(h).second);
      s.note(69, 0);
      s.note(60, 0);
      for (int i = 0; i < 12000; i++) s.next();
      assert(s.next() == 0);
      for (int i = 0; i < 128; i++) s.note(i, 127);
      for (int i = 0; i < 4096; i++) assert(abs(s.next()) <= 28800);
      s.panic();
    }
}
