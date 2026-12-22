// The host task owns MIDI and storage. Only a screen snapshot crosses to the panel task.
#ifdef LIL_RLCD
#include "live.h"
#include "stage.h"

#include <Arduino.h>
#include <Preferences.h>

#include <mutex>

#include "lil.h"
#include "midi.h"

namespace live {
namespace {
std::mutex lock;
Screen view{};
Preferences prefs;
bool ready;
enum Device { None,
              Felucca,
              Probe,
              Shrub };
Device device;
int port = -1, indexNow = -1, total, favorite = -1, resume = -1, pending = -1;
uint32_t serial, pollAt, sentAt, saveAt, attachedAt;
bool edited, waiting, changed;
uint8_t seq;
char name[17], last[24];
const char* notice = "";
enum Action { Browse,
              Back,
              Firmware,
              Save,
              Recall,
              First,
              End };
Action action;

void openStore() {
  if (ready)
    return;
  ready = prefs.begin("fm1-live", false);
  if (ready)
    prefs.getString("installed", last, sizeof last);
}
const char* key(bool star) {
  return device == Felucca ? (star ? "fel-star" : "fel-pc") : (star ? "sh-star" : "sh-index");
}
void flush() {
  if (changed && pending < 0 && ready && indexNow >= 0 && prefs.getInt(key(false), -1) != indexNow)
    prefs.putInt(key(false), indexNow);
  changed = false;
}
void attach(int d, uint32_t id, Device kind) {
  flush();
  port = d;
  serial = id;
  device = kind;
  action = Browse;
  name[0] = 0;
  indexNow = pending = -1;
  edited = waiting = false;
  notice = "";
  attachedAt = millis();
  pollAt = attachedAt + 750;
  total = kind == Felucca ? 128 : 0;
  resume = kind != None && ready ? prefs.getInt(key(false), -1) : -1;
  favorite = kind != None && ready ? prefs.getInt(key(true), -1) : -1;
}
void scan() {
  for (int d = 0; d < MIDI_USB; ++d) {
    midi::Dev v;
    if (!midi::dev(d, v) || !v.on)
      continue;
    Device kind = None;
    if (v.vid == 0x1209 && !strcasecmp(v.base, "Felucca"))
      kind = Felucca;
    else if (!strcasecmp(v.base, "M-VAVE FM-1") || !strcasecmp(v.base, "SHRUB"))
      kind = Probe;
    if (kind == None)
      continue;
    if (d != port || serial != v.serial)
      attach(d, v.serial, kind);
    return;
  }
  if (port >= 0)
    attach(-1, 0, None);
}
bool send(const uint8_t* data, int n) {
  midi::Dev v;
  return port >= 0 && midi::dev(port, v) && v.on && v.serial == serial && midi::sendWait(port, data, n, 200);
}
void selectPreset(int i) {
  if (i < 0 || i >= total || edited || pending >= 0)
    return;
  resume = -1;
  if (device == Felucca) {
    uint8_t pc[] = {0xc0, uint8_t(i)};
    if (!send(pc, 2)) {
      notice = "SEND FAILED";
      return;
    }
    indexNow = i;
    notice = "CH 1 / PC QUEUED";
    changed = !edited;
    saveAt = millis() + 900;
  } else if (device == Shrub) {
    if (millis() - sentAt > 2000) {
      notice = "WAIT FOR STATE";
      return;
    }
    uint8_t request[] = {0xf0, 0x22, 0x24, 0x35, 0x24, uint8_t((++seq) & 127), uint8_t(i & 127), uint8_t(i >> 7), 0xf7};
    waiting = false;
    if (!send(request, sizeof request)) {
      notice = "SEND FAILED";
      return;
    }
    pending = i;
    pollAt = millis() + 180;
    notice = "LOADING";
  }
}
enum Event { Idle,
             Tap,
             Double,
             Hold };
Event button() {
  static bool armed = false, down = false, tap = false;
  static uint32_t start, released;
  bool pressed = digitalRead(BOOT_PIN) == LOW;
  uint32_t now = millis();
  if (!armed) {
    armed = !pressed;
    return Idle;
  }
  if (pressed && !down) {
    down = true;
    start = now;
  }
  if (!pressed && down) {
    down = false;
    if (now - start < 35)
      return Idle;
    if (now - start >= 800) {
      tap = false;
      return Hold;
    }
    if (tap) {
      tap = false;
      return Double;
    }
    tap = true;
    released = now;
  }
  if (tap && !down && now - released >= 300) {
    tap = false;
    return Tap;
  }
  return Idle;
}
bool input(Event e) {
  if (e == Idle)
    return false;
  if (action == Browse) {
    if (e == Hold)
      action = Back;
    else if (total)
      selectPreset(indexNow < 0 ? (e == Tap ? 0 : total - 1) : (indexNow + (e == Tap ? 1 : total - 1)) % total);
  } else if (e == Hold) {
    Action chosen = action;
    action = Browse;
    if (chosen == Firmware) {
      flush();
      return true;
    }
    if (chosen == Save && indexNow >= 0 && ready && prefs.putInt(key(true), indexNow))
      favorite = indexNow;
    if (chosen == Recall)
      selectPreset(favorite);
    if (chosen == First)
      selectPreset(0);
  } else {
    int count = total ? int(End) - 1 : 2;
    action = Action(1 + (action - 1 + (e == Tap ? 1 : count - 1)) % count);
  }
  return false;
}
void render() {
  Screen s{};
  snprintf(s.title, sizeof s.title, "%s", device == Shrub ? "SHRUB" : device == Felucca ? "FELUCCA"
                                                                                        : "FM-1 REMOTE");
  if (action != Browse) {
    const char* items[] = {"", "BACK", "FIRMWARE MENU", "PIN PRESET", "GO TO PIN", "FIRST PRESET"};
    snprintf(s.patch, sizeof s.patch, "%s", items[action]);
    if (action == Firmware)
      snprintf(s.detail, sizeof s.detail, "STOPS AUDIO / SAVE EDITS FIRST");
    else if (favorite >= 0)
      snprintf(s.detail, sizeof s.detail, "PIN %d", favorite + 1);
    snprintf(s.hint, sizeof s.hint, "TAP MOVE / HOLD CHOOSE");
  } else {
    if (!total) {
      snprintf(s.patch, sizeof s.patch, "%s", device == Probe ? "CHECKING FM-1" : device == Shrub ? "NO STATE"
                                                                                                  : "USB STANDBY");
      if (last[0])
        snprintf(s.detail, sizeof s.detail, "LAST INSTALL %.23s", last);
    } else {
      if (name[0])
        snprintf(s.patch, sizeof s.patch, "%s", name);
      else if (indexNow >= 0)
        snprintf(s.patch, sizeof s.patch, "PROGRAM %d", indexNow + 1);
      else
        snprintf(s.patch, sizeof s.patch, "CH 1 READY");
      if (indexNow >= 0)
        snprintf(s.detail, sizeof s.detail, "%d/%d %s%s", indexNow + 1, total, indexNow == favorite ? "PIN " : "", edited ? "EDITED / SAVE FIRST" : notice);
      else
        snprintf(s.detail, sizeof s.detail, "%s", notice);
    }
    snprintf(s.hint, sizeof s.hint, "%s", total ? "TAP NEXT / DOUBLE PREV / HOLD MENU" : "HOLD BOOT FOR MENU");
  }
  std::lock_guard<std::mutex> guard(lock);
  view = s;
}
}  // namespace
Screen screen() {
  std::lock_guard<std::mutex> guard(lock);
  return view;
}
void installed(const char* file) {
  openStore();
  if (ready)
    prefs.putString("installed", file);
}
void received(int d, const uint8_t* m, uint32_t n) {
  if (!waiting || d != port || n < 36 || m[0] != 0xf0 || m[1] != 0x22 || m[2] != 0x24 || m[3] != 0x35 || m[4] != 0x31 || m[5] != (seq & 127) || m[6] || m[n - 1] != 0xf7)
    return;
  for (unsigned i = 7; i < n - 1; i++)
    if (m[i] > 127)
      return;
  int i = m[7] + 128 * m[8], count = m[9] + 128 * m[10];
  if (i >= count)
    return;
  waiting = false;
  device = Shrub;
  total = count;
  bool wasEdited = edited;
  edited = m[12] & 4;
  for (int j = 0; j < 16; ++j) name[j] = m[13 + j] >= 32 && m[13 + j] < 127 ? m[13 + j] : 0;
  if (indexNow != i || (wasEdited && !edited)) {
    indexNow = i;
    changed = !edited;
    saveAt = millis() + 900;
  }
  notice = pending >= 0 && pending != i ? "LOAD UNCONFIRMED" : "";
  pending = -1;
  int saved = resume;
  resume = -1;
  if (!edited && saved >= 0 && saved < count && saved != i && !(n >= 39 && (m[36] || m[37])))
    selectPreset(saved);
}
#ifdef LIL_AMOLED
static bool launch;
bool linkRequested() {bool requested=launch;launch=false;return requested;}
#endif
bool tick() {
  openStore();
  scan();
  uint32_t now = millis();
  if (device == Felucca && resume >= 0 && now - attachedAt >= 900) {
    int i = resume;
    resume = -1;
    selectPreset(i);
  }
  if ((device == Probe || device == Shrub) && int32_t(now - pollAt) >= 0) {
    if (waiting && device == Shrub) {
      notice = "NO STATE";
      edited = false;
      total = 0;
      pending = -1;
      changed = false;
    }
    uint8_t q[] = {0xf0, 0x22, 0x24, 0x35, 0x21, uint8_t((++seq) & 127), 0xf7};
    waiting = send(q, sizeof q);
    if (!waiting) {
      total = 0;
      pending = -1;
      changed = false;
    }
    sentAt = now;
    pollAt = now + 1000;
  }
  if (changed && pending < 0 && int32_t(now - saveAt) >= 0)
    flush();
#ifdef LIL_AMOLED
  switch(stage::take()){
   case stage::Previous: input(Double);break;
   case stage::Next: input(Tap);break;
   case stage::Pin: if(indexNow>=0&&total&&ready&&prefs.putInt(key(true),indexNow)) favorite=indexNow;break;
   case stage::Recall: selectPreset(favorite);break;
   case stage::Link: flush();launch=true;break;
   case stage::Picker: flush();return true;
   default:break;
  }
#else
  if (input(button()))
    return true;
#endif
  render();
  return false;
}
}  // namespace live
#endif
