// Waveshare ESP32-S3-Touch-AMOLED-1.75-B, CO5300 QSPI and CST9217.
#ifdef LIL_AMOLED
#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>
#include <driver/spi_master.h>

#include "banks.h"
#include "lil.h"
#include "live.h"
#include "sound.h"
namespace {
using namespace stage;
struct felucca_font_t {
  uint8_t h, pad, first, last;
  const uint8_t *adv, *bw;
  const uint16_t* off;
  const uint8_t* data;
};
#include "../third_party/fomajam/platform/gen/felucca_font.h"
spi_device_handle_t spi;
uint16_t* pixels;
uint16_t* strip;
std::atomic<int> progress;
bool panelOK, touchOK;
std::atomic<bool> notified;
std::atomic<int> orientation{3};
std::atomic<int> lastX{-1}, lastY{-1};
void IRAM_ATTR signalTouch() { notified.store(true, std::memory_order_relaxed); }
int page, armed, key = -1;
uint32_t until;
constexpr uint16_t ink = 0x0843, white = 0xf7bf, mint = 0x57ba, gold = 0xfda9, red = 0xfb6d, slate = 0x19ca, dim = 0x9d76;
void tx(uint8_t c, const void* bytes = nullptr, int len = 0, bool quad = false) {
  spi_transaction_t t{};
  t.cmd = quad ? 0x32 : 0x02;
  t.addr = uint32_t(c) << 8;
  t.length = len * 8;
  t.tx_buffer = bytes;
  if (quad)
    t.flags = SPI_TRANS_MODE_QIO;
  if (spi_device_polling_transmit(spi, &t) != ESP_OK)
    panelOK = false;
}
void display() {
  spi_bus_config_t b{};
  b.sclk_io_num = 38;
  b.data0_io_num = 4;
  b.data1_io_num = 5;
  b.data2_io_num = 6;
  b.data3_io_num = 7;
  b.max_transfer_sz = 466 * 16;
  if (spi_bus_initialize(SPI2_HOST, &b, SPI_DMA_CH_AUTO))
    return;
  spi_device_interface_config_t c{};
  c.command_bits = 8;
  c.address_bits = 24;
  c.clock_speed_hz = 40000000;
  c.spics_io_num = 12;
  c.flags = SPI_DEVICE_HALFDUPLEX;
  c.queue_size = 1;
  if (spi_bus_add_device(SPI2_HOST, &c, &spi))
    return;
  pixels = (uint16_t*)ps_malloc(466 * 466 * 2);
  strip = (uint16_t*)heap_caps_malloc(466 * 16, MALLOC_CAP_DMA);
  if (!pixels || !strip)
    return;
  pinMode(39, OUTPUT);
  digitalWrite(39, LOW);
  delay(20);
  digitalWrite(39, HIGH);
  delay(150);
  panelOK = true;
  const uint8_t init[][2] = {{0xfe, 32}, {0x19, 16}, {0x1c, 160}, {0xfe, 0}, {0xc4, 128}, {0x3a, 85}, {0x35, 0}, {0x53, 32}, {0x51, 160}, {0x63, 255}};
  for (auto& r : init) tx(r[0], r + 1, 1);
  tx(0x11);
  delay(600);
  tx(0x29);
}
void show() {
  uint8_t x[] = {0, 6, 1, 215};
  tx(0x2a, x, 4);
  for (int y = 0; y < 466; y += 8) {
    int rows = min(8, 466 - y), end = y + rows - 1;
    uint8_t row[] = {uint8_t(y >> 8), uint8_t(y), uint8_t(end >> 8), uint8_t(end)};
    tx(0x2b, row, 4);
    memcpy(strip, pixels + 466 * y, rows * 932);
    tx(0x2c, strip, rows * 932, true);
  }
}
void rect(int x, int y, int w, int h, uint16_t color, int radius = 0) {
  for (int j = 0; j < h; ++j) {
    int dy = max(0, radius - min(j, h - j - 1));
    int cut = radius ? radius - int(sqrtf(radius * radius - dy * dy)) : 0;
    for (int i = cut; i < w - cut; ++i) pixels[(j + y) * 466 + x + i] = __builtin_bswap16(color);
  }
}
void label(int cx, int cy, const char* s, int scale, uint16_t color) {
  int x = cx - int(strlen(s)) * 4 * scale, y = cy - 8 * scale;
  for (; *s; s++, x += 8 * scale) {
    int g = (*s < 32 || *s > 126 ? '?' : *s) - 32, w = FONT_S.bw[g];
    for (int j = 0; j < 16; j++)
      for (int i = 0; i < w; i++) {
        uint8_t b = FONT_S.data[FONT_S.off[g] + j * ((w + 1) / 2) + i / 2];
        int left = x + (i - 2) * scale, top = y + j * scale;
        if (((i & 1 ? b : b >> 4) & 15) >= 7 && left >= 0 && left + scale <= 466 && top >= 0 && top + scale <= 466)
          rect(left, top, scale, scale, color);
      }
  }
}
void pad(int x, int y, int w, const char* title, uint16_t color = slate) {
  rect(x - w / 2, y - 26, w, 52, color, 14);
  label(x, y, title, strlen(title) * 16 > w - 8 ? 1 : 2, color == slate ? white : ink);
}
bool touch(int& x, int& y) {
  uint8_t buf[15];
  Wire.beginTransmission(0x5a);
  Wire.write(0xd0);
  Wire.write(0);
  if (Wire.endTransmission(false) || Wire.requestFrom(0x5a, 15) != 15)
    return false;
  Wire.readBytes(buf, 15);
  Wire.beginTransmission(0x5a);
  Wire.write(0xd0);
  Wire.write(0);
  Wire.write(0xab);
  Wire.endTransmission();
  x = buf[1] * 16 + (buf[3] >> 4);
  y = buf[2] * 16 + (buf[3] & 15);
  if (buf[6] != 0xab || !(buf[5] & 127) || (buf[0] & 15) != 6 || x >= 466 || y >= 466)
    return false;
  // Waveshare 08_ES8311 uses both axes mirrored at CO5300 rotation zero.
  int axes = orientation;
  if (axes & 4)
    std::swap(x, y);
  if (axes & 1)
    x = 465 - x;
  if (axes & 2)
    y = 465 - y;
  return true;
}
bool nearY(int y, int center) { return abs(y - center) <= 26; }
bool ready(Led state) { return state == LED_READY || state == LED_ROUTING; }
void tap(int x, int y, Led state) {
  lastX = x;
  lastY = y;
  touches++;
  if (armed) {
    int choice = armed;
    armed = 0;
    if (nearY(y, 292) && x >= 151 && x <= 315 && millis() - until + 5000 >= 500) {
      if (choice == 3)
        control(7);
      else if (ready(state))
        ask(choice == 1 ? Link : Picker);
    }
    return;
  }
  if (nearY(y, 65) && x >= 94 && x <= 372) {
    page = x < 233 ? 0 : 1;
    return;
  }
  if (!page) {
    if (nearY(y, 132)) {
      if (x < 120)
        control(1);
      else if (x > 346)
        control(2);
    } else if (nearY(y, 202)) {
      if (x < 120)
        control(3);
      else if (x > 346)
        control(4);
    } else if (nearY(y, 275) && x >= 55 && x < 411) {
      key = 60 + (x - 55) / 51;
      hit(key, 104);
    } else if (nearY(y, 346) && x >= 70 && x <= 396) {
      if (x < 176)
        control(5);
      else if (x < 286)
        control(6);
      else {
        armed = 3;
        until = millis() + 5000;
      }
    }
  } else if (ready(state) && source < 0) {
    if (nearY(y, 202)) {
      if (x < 130)
        ask(Previous);
      else if (x > 336)
        ask(Next);
    }
    if (nearY(y, 272)) {
      if (x < 216)
        ask(Pin);
      else if (x > 250)
        ask(Recall);
    }
    if (nearY(y, 346) && x >= 70 && x <= 396 && transport == 0) {
      armed = x < 233 ? 1 : 2;
      until = millis() + 5000;
    }
  }
}
void render(Led state, live::Screen s) {
  int b = bank, t = transport;
  rect(0, 0, 466, 466, ink);
  if (armed) {
    label(233, 105, "CONFIRM", 2, gold);
    label(233, 165, armed == 1 ? "RAM LINK" : armed == 2 ? "FM-1 MENU"
                                                         : "CLEAR TRACK",
          3, white);
    label(233, 226, armed == 3 ? "ERASE THIS LANE" : "STOPS FM-1 AUDIO", 2, red);
    pad(233, 292, 164, "CONTINUE", gold);
    label(233, 356, "ELSEWHERE TO CANCEL", 2, white);
  } else if (state >= LED_LOOKING) {
    const char* names[] = {"CONNECTING", "RESTART FM-1", "FM-1 MENU", "BACKUP", "INSTALL", "DONE", "STOPPED"};
    label(233, 194, names[state - LED_LOOKING], 3, mint);
    label(233, 264, state == LED_PICK ? "USE SEL AND OCT+" : state == LED_FAILED ? "CHECK LOG.TXT"
                                                                                 : "KEEP USB CONNECTED",
          2, white);
    rect(103, 312, 260 * constrain(progress.load(), 0, 100) / 100, 6, mint);
  } else {
    pad(165, 65, 124, "SYNTH", !page ? mint : slate);
    pad(301, 65, 124, "FM-1", page ? mint : slate);
    if (!page) {
      pad(88, 132, 70, "<");
      pad(378, 132, 70, ">");
      label(233, 132, engineName(b), 3, mint);
      if (b / 128 == 3)
        label(233, 165, fel_name(b % 128), 1, dim);
      pad(72, 202, 76, "-");
      pad(394, 202, 76, "+");
      label(233, 202, patchName(b), strlen(patchName(b)) > 9 ? 2 : 3, white);
      for (int j = 0; j < 7; j++) {
        const char* notes[] = {"C", "C#", "D", "D#", "E", "F", "F#"};
        pad(79 + 51 * j, 275, 46, notes[j], key == 60 + j ? gold : slate);
      }
      pad(123, 346, 98, t ? "STOP" : "PLAY", t ? mint : slate);
      pad(233, 346, 98, "REC", t == 2 ? red : slate);
      pad(343, 346, 98, "CLEAR");
      if (t)
        rect(121 + beat * 14, 383, 12, 5, gold);
      label(233, 407, !audioOK ? "AUDIO ERROR" : source >= 0       ? "FM-1 LINK"
                                             : state == LED_DISK   ? "USB DRIVE"
                                             : state == LED_SERIAL ? "USB SERIAL"
                                                                   : "ESP32 LIVE",
            2, audioOK ? dim : red);
    } else if (!ready(state)) {
      label(233, 190, "USB COMPUTER", 3, mint);
      label(233, 252, "EJECT AND CONNECT", 2, white);
      label(233, 300, "TO THE FM-1", 2, white);
    } else {
      if (source >= 0) {
        label(233, 125, "RAM LINK", 2, mint);
        label(233, 184, engineName(b), 3, white);
        label(233, 246, patchName(b), 2, gold);
        label(233, 320, "TAP SYNTH TO PLAY", 2, dim);
        label(233, 367, "REBOOT FM-1 TO EXIT", 1, dim);
        show();
        return;
      }
      label(233, 119, s.title, 2, mint);
      label(233, 160, s.detail, 1, dim);
      pad(79, 202, 74, "<");
      pad(387, 202, 74, ">");
      label(233, 202, s.patch, strlen(s.patch) > 13 ? 1 : 2, white);
      pad(146, 272, 148, "PIN");
      pad(320, 272, 148, "RECALL");
      pad(152, 346, 150, "RAM LINK", gold);
      pad(314, 346, 150, "FIRMWARE");
      label(233, 406, t ? "STOP LOOP FIRST" : "TOOLS", 2, dim);
    }
  }
  show();
}
}  // namespace
void rlcdProgress(int p) { progress = p; }
void rlcdBegin() {
  Preferences pref;
  if (pref.begin("stage", true))
    orientation = pref.getInt("axes", 3) & 7;
  pref.end();
  Wire.begin(15, 14, 400000);
  pinMode(40, OUTPUT);
  digitalWrite(40, LOW);
  delay(10);
  digitalWrite(40, HIGH);
  delay(120);
  Wire.beginTransmission(0x5a);
  touchOK = Wire.endTransmission() == 0;
  pinMode(11, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(11), signalTouch, FALLING);
  startAudio();
  display();
}
void rlcdStatus(Led state) {
  static uint32_t old = ~0u;
  static int lastBank = -1;
  static live::Screen was{};
  static bool down;
  static uint32_t seen;
  persist();
  if (!panelOK)
    return;
  if (armed && int32_t(millis() - until) >= 0)
    armed = 0;
  int x, y;
  if (touchOK && notified.exchange(false) && touch(x, y)) {
    seen = millis();
    if (!down && state < LED_LOOKING)
      tap(x, y, state);
    down = true;
  } else if (down && millis() - seen > 80) {
    if (key >= 0)
      hit(key, 0);
    key = -1;
    down = false;
  }
  auto s = live::screen();
  uint32_t code = int(state) + 16 * page + 32 * armed + 2048 * transport + 8192 * (key + 1) + 1048576 * (source >= 0) + 2097152 * (transport ? beat.load() : 0) + 33554432u * progress;
  int currentBank = bank;
  if (currentBank != lastBank || code != old || memcmp(&was, &s, sizeof s)) {
    lastBank = currentBank;
    old = code;
    was = s;
    render(state, s);
  }
}
void panelOrientation(int axes) {
  Preferences pref;
  if (axes >= 0 && axes <= 7 && pref.begin("stage", false) && pref.putInt("axes", axes))
    orientation = axes;
  pref.end();
}
void panelReport(char* out, int size) { snprintf(out, size, "panel=%d touchChip=%d axes=%d x=%d y=%d", panelOK, touchOK, orientation.load(), lastX.load(), lastY.load()); }
#endif
