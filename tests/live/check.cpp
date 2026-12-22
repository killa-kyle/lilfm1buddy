// g++ -std=c++17 -Itests/live -Ithird_party/fm1buddy/src/app tests/live/check.cpp -o /tmp/live-check
#define LIL_RLCD
#include <cassert>

#include "../../esp32/live.cpp"
using namespace live;
midi::Dev usb{};
std::vector<uint8_t> packet;
bool midi::dev(int d, Dev& v) {
  v = usb;
  return d == 0;
}
bool midi::sendWait(int, const uint8_t* m, uint32_t n, uint32_t) {
  packet.assign(m, m + n);
  return true;
}
bool step(int ms) {
  now += ms;
  return tick();
}
void press(int ms) {
  level = 0;
  step(10);
  level = 1;
  step(ms);
}
int main() {
  step(10);
  usb.on = true;
  strcpy(usb.base, "Other");
  step(1500);
  assert(packet.empty());
  usb.vid = 0x1209;
  strcpy(usb.base, "Felucca");
  step(10);
  step(1000);
  assert(packet.empty());
  press(60);
  step(320);
  assert(packet == std::vector<uint8_t>({0xc0, 0}));
  press(50);
  press(50);
  step(320);
  assert(packet[1] == 127);
  input(Hold);
  input(Tap);
  input(Tap);
  input(Hold);
  assert(favorite == 127);
  input(Tap);
  assert(packet[1] == 0);
  input(Hold);
  input(Tap);
  input(Tap);
  input(Tap);
  input(Hold);
  assert(packet[1] == 127);
  usb.on = false;
  step(10);
  packet.clear();
  usb.on = true;
  usb.serial++;
  step(10);
  step(1000);
  assert(packet == std::vector<uint8_t>({0xc0, 127}));
  prefs.putInt("sh-index", 140);
  strcpy(usb.base, "M-VAVE FM-1");
  usb.serial++;
  step(20);
  step(800);
  assert(packet[4] == 0x21);
  uint8_t m[39] = {0xf0, 0x22, 0x24, 0x35, 0x31, 0, 0, 2, 0, 0, 2, 0, 0, 'B'};
  m[38] = 0xf7;
  received(0, m, 39);
  assert(device == Probe);
  m[5] = packet[5];
  received(0, m, 13);
  assert(device == Probe);
  m[12] = 4;
  received(0, m, 39);
  input(Tap);
  assert(device == Shrub && packet[4] == 0x21);
  usb.serial++;
  step(10);
  step(800);
  m[5] = packet[5];
  m[12] = 0;
  received(0, m, 39);
  assert(packet[4] == 0x24 && packet[6] == 12 && packet[7] == 1);
  usb.on = false;
  step(10);
  assert(prefs.getInt("sh-index", -1) == 140);
  usb.on = true;
  usb.serial++;
  step(10);
  step(800);
  m[5] = packet[5];
  received(0, m, 39);
  step(210);
  m[5] = packet[5];
  m[7] = 12;
  m[8] = 1;
  received(0, m, 39);
  step(10);
  assert(indexNow == 140 && pending < 0 && screen().patch[0] == 'B');
  step(1100);
  step(1100);
  assert(total == 0);
  assert(!input(Hold) && !input(Tap) && input(Hold));
}
