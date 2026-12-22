// Waveshare ESP32-S3-RLCD-4.2. Status only, so a slow panel never stalls the USB host.
// ST7305 init values and packing adapted from Waveshare display_bsp.cpp (Apache-2.0)
// https://github.com/waveshareteam/ESP32-S3-RLCD-4.2/tree/eb1f63427d735a22b9c30e22fa63ebddae1834d3
#if defined(LIL_RLCD) && !defined(LIL_AMOLED)
#include <Arduino.h>
#include <SPI.h>

#include <atomic>

#include "lil.h"
#include "live.h"

namespace {
struct felucca_font_t {
  uint8_t h, pad, first, last;
  const uint8_t *adv, *bw;
  const uint16_t* off;
  const uint8_t* data;
};
#include "../third_party/fomajam/platform/gen/felucca_font.h"

constexpr int CS = 40, DC = 5, RST = 41;
SPIClass panel(HSPI);
uint8_t* frame;
std::atomic<int> percent{-1};
const char* const messages[][2] = {
    {"STANDBY", "BOOT TO WAKE"},
    {"USB DRIVE", "EJECT BEFORE UNPLUGGING"},
    {"EJECTED", "CONNECT TO FM-1"},
    {"READY", "BOOT FOR FM-1 MENU"},
    {"MIDI ROUTER", "BOOT FOR FM-1 MENU"},
    {"CONNECTING", "CHECK USB DATA CABLE"},
    {"RESTART FM-1", "POWER FM-1 OFF THEN ON"},
    {"FM-1 MENU", "SEL TO MOVE   OCT+ TO PICK"},
    {"BACKING UP", "KEEP USB CONNECTED"},
    {"INSTALLING", "KEEP USB CONNECTED"},
    {"COMPLETE", "FM-1 RESTARTING"},
    {"STOPPED", "CHECK LOG.TXT ON DRIVE"},
};
static_assert(sizeof(messages) / sizeof(messages[0]) == LED_FAILED + 1);

void send(uint8_t command, const uint8_t* data, size_t n) {
  digitalWrite(CS, LOW);
  digitalWrite(DC, LOW);
  panel.transfer(command);
  if (n) {
    digitalWrite(DC, HIGH);
    panel.writeBytes(data, n);
  }
  digitalWrite(CS, HIGH);
}

void pixel(int x, int y, bool black) {
  if ((unsigned)x >= 400 || (unsigned)y >= 300)
    return;
  y = 299 - y;
  uint8_t& v = frame[(x / 2) * 75 + y / 4];
  uint8_t bit = 128 >> ((y % 4) * 2 + (x % 2));
  if (black)
    v &= ~bit;
  else
    v |= bit;
}

void bar(int y, int width, int height) {
  for (int j = y; j < y + height; ++j)
    for (int x = 20; x < 20 + width; ++x) pixel(x, j, true);
}

void text(int y, const char* s, int scale, bool black = true) {
  int x = (400 - 8 * scale * (int)strlen(s)) / 2;
  for (; *s; ++s, x += scale * 8) {
    unsigned ch = (unsigned char)*s;
    int g = (ch >= FONT_S.first && ch <= FONT_S.last ? ch : '?') - FONT_S.first;
    int w = FONT_S.bw[g];
    for (int j = 0; j < FONT_S.h; ++j)
      for (int i = 0; i < w; ++i) {
        uint8_t v = FONT_S.data[FONT_S.off[g] + j * ((w + 1) / 2) + i / 2];
        if (((i & 1) ? (v & 15) : (v >> 4)) < 8)
          continue;
        for (int b = 0; b < scale; ++b)
          for (int a = 0; a < scale; ++a)
            pixel(x + (i - FONT_S.pad) * scale + a, y + j * scale + b, black);
      }
  }
}
}  // namespace

void rlcdProgress(int value) { percent = value; }

void rlcdStatus(Led state) {
  static int last = -1, previous = -1;
  int p = (state == LED_READING || state == LED_WRITING) ? percent.load() : -1;
  static live::Screen old{};
  live::Screen current{};
  if (state == LED_READY || state == LED_ROUTING) current = live::screen();
  if (last == state && previous == p && !memcmp(&old, &current, sizeof old))
    return;
  if (!frame)
    return;
  old = current;
  last = state;
  previous = p;
  memset(frame, 0xff, 15000);
  bar(20, 360, 52);
  if (current.title[0]) {
    text(30, current.title, 2, false);
    text(97, current.patch, strlen(current.patch) > 15 ? 2 : 3);
    text(161, current.detail, strlen(current.detail) > 23 ? 1 : 2);
    bar(214, 360, 2);
    text(242, current.hint, strlen(current.hint) > 23 ? 1 : 2);
  } else {
    text(30, "LIL FM1 BUDDY", 2, false);
    text(106, messages[state][0], 3);
    if (p >= 0) {
      bar(168, 360, 2);
      bar(172, 360 * p / 100, 12);
      bar(186, 360, 2);
    } else {
      bar(181, 360, 2);
    }
    text(213, messages[state][1], strlen(messages[state][1]) > 23 ? 1 : 2);
    text(263, "WAVESHARE  /  RLCD 4.2", 1);
  }
  panel.beginTransaction(SPISettings(10000000, MSBFIRST, SPI_MODE0));
  const uint8_t cols[] = {0x12, 0x2a}, rows[] = {0, 0xc7};
  send(0x2a, cols, 2);
  send(0x2b, rows, 2);
  send(0x2c, frame, 15000);
  panel.endTransaction();
}

void rlcdBegin() {
  frame = (uint8_t*)ps_malloc(15000);
  if (!frame)
    return;
  for (int pin : {CS, DC, RST}) pinMode(pin, OUTPUT);
  digitalWrite(CS, HIGH);
  panel.begin(11, -1, 12, -1);
  digitalWrite(RST, HIGH);
  delay(50);
  digitalWrite(RST, LOW);
  delay(20);
  digitalWrite(RST, HIGH);
  delay(50);
  static const struct {
    uint8_t cmd, len, data[10];
  } init[] = {
      {0xD6, 2, {0x17, 0x02}},
      {0xD1, 1, {0x01}},
      {0xC0, 2, {0x11, 0x04}},
      {0xC1, 4, {0x69, 0x69, 0x69, 0x69}},
      {0xC2, 4, {0x19, 0x19, 0x19, 0x19}},
      {0xC4, 4, {0x4B, 0x4B, 0x4B, 0x4B}},
      {0xC5, 4, {0x19, 0x19, 0x19, 0x19}},
      {0xD8, 2, {0x80, 0xE9}},
      {0xB2, 1, {0x02}},
      {0xB3, 10, {0xE5, 0xF6, 0x05, 0x46, 0x77, 0x77, 0x77, 0x77, 0x76, 0x45}},
      {0xB4, 8, {0x05, 0x46, 0x77, 0x77, 0x77, 0x77, 0x76, 0x45}},
      {0x62, 3, {0x32, 0x03, 0x1F}},
      {0xB7, 1, {0x13}},
      {0xB0, 1, {0x64}},
      {0x11, 0, {0}},
      {0xC9, 1, {0}},
      {0x36, 1, {0x48}},
      {0x3A, 1, {0x11}},
      {0xB9, 1, {0x20}},
      {0xB8, 1, {0x29}},
      {0x21, 0, {0}},
      {0x2A, 2, {0x12, 0x2A}},
      {0x2B, 2, {0, 0xC7}},
      {0x35, 1, {0}},
      {0xD0, 1, {0xFF}},
      {0x38, 0, {0}},
      {0x29, 0, {0}},
  };
  panel.beginTransaction(SPISettings(10000000, MSBFIRST, SPI_MODE0));
  for (const auto& item : init) {
    send(item.cmd, item.data, item.len);
    if (item.cmd == 0x11)
      delay(120);
  }
  panel.endTransaction();
}
#endif
