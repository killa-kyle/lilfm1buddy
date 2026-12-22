#ifdef LIL_AMOLED
#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>
#include <driver/i2s_std.h>

#include <atomic>

#include "midi.h"
#include "sound.h"
#include "stage.h"
#include "voice.h"

namespace stage {
std::atomic<int> bank, transport, beat, source{-1};
std::atomic<bool> audioOK, panic;
std::atomic<uint32_t> touches;
static QueueHandle_t events;
static i2s_chan_handle_t channel;
static uint32_t lastFrame;
static uint8_t lastSeq;
static uint32_t held;
static int base;
static std::atomic<int> changes, peak;
static std::atomic<int> request;
struct Event {
  int key, velocity;
};
static void event(int key, int vel) {
  Event e{key, vel};
  if (events && !xQueueSend(events, &e, 0))
    panic = true;
}
void usb(int d, const uint8_t* p) {
  int cmd = p[1] >> 4;
  if ((p[0] & 15) != cmd)
    return;
  if (cmd == 9 || cmd == 8)
    event((d << 12) | ((p[1] & 15) << 7) | (p[2] & 127), cmd == 9 ? p[3] & 127 : 0);
  if (cmd == 11 && (p[2] == 123 || p[2] == 120))
    panic = true;
}
void hit(int n, int v) { event(0x10000 + n, v); }
void control(int action) { event(-action, 0); }
void ask(Command cmd) { request = cmd; }
Command take() { return Command(request.exchange(0)); }
void packet(int d, const uint8_t* m, unsigned n) {
  if (n != 14 || m[1] != 0x7d || m[2] != 'L' || m[3] != 'S' || m[13] != 0xf7 || m[9] > 6)
    return;
  midi::Dev v;
  if (!midi::dev(d, v) || !v.on || v.vid != 0x1209 || v.pid != 2)
    return;
  bool fresh = source != d || lastSeq != m[4];
  lastSeq = m[4];
  source = d;
  lastFrame = millis();
  if (fresh) {
    if (m[10])
      control(m[10] == 1 ? 1 : 2);
    if (m[11])
      control(m[11] == 1 ? 3 : 4);
    if (m[12] & 1)
      control(5);
    if (m[12] & 2)
      control(6);
  }
  uint32_t keys = m[5] | m[6] << 7 | m[7] << 14 | m[8] << 21;
  int root = 17 + 12 * m[9];
  for (int i = 0; i < 27; ++i) {
    uint32_t bit = 1u << i;
    if ((held & bit) && (!(keys & bit) || root != base))
      event(0x20000 + base + i, 0);
    if ((keys & bit) && (!(held & bit) || root != base))
      event(0x20000 + root + i, 105);
  }
  held = keys;
  base = root;
}
void service() {
  static uint32_t sent;
  static int previous = -1;
  static uint32_t mounts[MIDI_USB];
  for (int d = 0; d < MIDI_USB; d++) {
    midi::Dev v;
    uint32_t id = midi::dev(d, v) && v.on ? v.serial : 0;
    if (mounts[d] && mounts[d] != id)
      panic = true;
    mounts[d] = id;
  }
  int d = source;
  if (d < 0)
    return;
  if (millis() - lastFrame > 500) {
    source = -1;
    held = 0;
    panic = true;
    return;
  }
  int b = bank, t = transport;
  if (previous != b + t * 16 || millis() - sent >= 300) {
    uint8_t msg[] = {0xf0, 0x7d, 'L', 'S', uint8_t(b), uint8_t(t), 0xf7};
    midi::send(d, msg, sizeof msg);
    sent = millis();
    previous = b + t * 16;
  }
}
// 64 sixteenth notes at 120 BPM, one lane per engine.
struct Song {
  uint8_t track, patch[3], notes[3][64];
};
static Song song, snapshot;
static portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
static Synth voices[3];
static void publish() {
  portENTER_CRITICAL(&guard);
  snapshot = song;
  portEXIT_CRITICAL(&guard);
  changes++;
}
void persist() {
  static int saved;
  static uint32_t changedAt;
  if (saved != changes) {
    saved = changes;
    changedAt = millis();
  }
  if (changedAt && millis() - changedAt > 1200 && transport != 2) {
    Song copy;
    portENTER_CRITICAL(&guard);
    copy = snapshot;
    portEXIT_CRITICAL(&guard);
    Preferences pref;
    if (pref.begin("stage", false) && pref.putBytes("phrase", &copy, sizeof copy) == sizeof copy)
      changedAt = 0;
    pref.end();
  }
}
void audio(void*) {
  int pos = 0, mode = 0, step = 0;
  int16_t out[128];
  for (;;) {
    if (panic.exchange(false))
      for (auto& v : voices) v.panic();
    Event e;
    while (xQueueReceive(events, &e, 0)) {
      int t = song.track;
      if (e.key < 0) {
        switch (-e.key) {
          case 1:
          case 2:
            song.track = (t + (e.key == -1 ? 2 : 1)) % 3;
            break;
          case 3:
          case 4:
            song.patch[t] = (song.patch[t] + (e.key == -3 ? 2 : 1)) % 3;
            break;
          case 5:
            mode = mode ? 0 : 1;
            pos = 0;
            step = 0;
            for (auto& v : voices) v.panic();
            break;
          case 6:
            mode = mode == 2 ? 1 : 2;
            break;
          case 7:
            memset(song.notes[t], 0, 64);
            voices[t].panic();
            break;
        }
        transport = mode;
        bank = song.track * 3 + song.patch[song.track];
        publish();
      } else if (!e.velocity) {
        for (auto& v : voices) v.note(e.key, 0);
      } else {
        voices[t].note(e.key, e.velocity);
        if (mode == 2) {
          song.notes[t][((pos + 2000) / 4000) % 64] = (e.key & 127) + 1;
          publish();
        }
      }
    }
    for (int t = 0; t < 3; t++) {
      voices[t].engine = t;
      voices[t].patch = song.patch[t];
    }
    int high = 0;
    for (int i = 0; i < 64; i++) {
      if (mode) {
        step = pos / 4000;
        if (pos % 4000 == 0) {
          beat = step / 4;
          for (int t = 0; t < 3; t++) {
            int note = song.notes[t][step];
            if (note)
              voices[t].note(0x40000 + note - 1, 96);
          }
        }
        if (pos % 4000 == 3000)
          for (auto& v : voices)
            for (auto& a : v.voice)
              if (a.key >= 0x40000)
                a.release = true;
        pos = (pos + 1) % 256000;
      }
      int sum = 0;
      for (auto& v : voices) sum += v.next();
      high = max(high, abs(sum));
      out[i * 2] = out[i * 2 + 1] = constrain(sum, -30000, 30000);
    }
    if (high > peak.load())
      peak = high;
    size_t written;
    if (i2s_channel_write(channel, out, sizeof out, &written, 100) != ESP_OK) {
      audioOK = false;
      vTaskDelay(1);
    }
  }
}
void startAudio() {
  Preferences pref;
  if (pref.begin("stage", true)) {
    if (pref.getBytesLength("phrase") == sizeof song)
      pref.getBytes("phrase", &song, sizeof song);
    pref.end();
  }
  if (song.track >= 3 || song.patch[0] >= 3 || song.patch[1] >= 3 || song.patch[2] >= 3)
    song = {};
  bank = song.track * 3 + song.patch[song.track];
  events = xQueueCreate(96, sizeof(Event));
  pinMode(46, OUTPUT);
  digitalWrite(46, LOW);
  i2s_chan_config_t cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  cfg.dma_desc_num = 4;
  cfg.dma_frame_num = 64;
  i2s_std_config_t stdcfg = {
      .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(32000),
      .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
      .gpio_cfg = {.mclk = GPIO_NUM_42, .bclk = GPIO_NUM_9, .ws = GPIO_NUM_45, .dout = GPIO_NUM_8, .din = I2S_GPIO_UNUSED}};
  if (!events || i2s_new_channel(&cfg, &channel, nullptr) || i2s_channel_init_std_mode(channel, &stdcfg) || i2s_channel_enable(channel))
    return;
  // ES8311, 8.192 MHz MCLK, 256x, Philips I2S, DAC only.
  const uint8_t regs[][2] = {{0, 31}, {0, 0}, {0, 128}, {1, 63}, {2, 0}, {3, 16}, {4, 16}, {5, 0}, {6, 3}, {7, 0}, {8, 255}, {9, 12}, {10, 12}, {13, 1}, {18, 0}, {19, 16}, {0x37, 8}, {0x32, 0xbf}};
  for (auto& r : regs) {
    Wire.beginTransmission(0x18);
    Wire.write(r, 2);
    if (Wire.endTransmission())
      return;
    if (!r[0])
      delay(20);
  }
  audioOK = xTaskCreatePinnedToCore(audio, "voices", 4096, nullptr, 5, nullptr, 1) == pdPASS;
  if (audioOK)
    digitalWrite(46, HIGH);
}
void audition() {
  if (!audioOK || transport != 0)
    return;
  peak = 0;
  for (int key : {60, 64, 67}) {
    event(0x30000 + key, 104);
    delay(240);
    event(0x30000 + key, 0);
    delay(100);
  }
}
void status(char* buf, int n) { snprintf(buf, n, "audio=%d peak=%d touch=%lu bank=%d mode=%d link=%d", int(audioOK.load()), peak.load(), (unsigned long)touches.load(), bank.load(), transport.load(), source.load()); }
}  // namespace stage
extern "C" void __real__ZN4midi2inEiPKh(int, const uint8_t*);
extern "C" void __wrap__ZN4midi2inEiPKh(int d, const uint8_t* p) {
  stage::usb(d, p);
  __real__ZN4midi2inEiPKh(d, p);
}
#endif
