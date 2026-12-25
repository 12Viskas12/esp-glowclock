#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "hw_config.h"

enum ClockMode : uint8_t { CM_NORMAL = 0, CM_NIGHT, CM_AUTO, CM_SECONDS, CM_TEMP, CM_ECONOMY, CM_COUNT };

namespace Settings {

struct Data {
  uint8_t mode;
  uint8_t level;
  bool h12;
  bool leadZero;
  bool nightSched;
  int8_t autoOffset;
};

static Data s = {CM_NORMAL, Cfg::DEFAULT_LEVEL, false, true, DEFAULT_NIGHT_SCHEDULE != 0, 0};
static Preferences prefs;
static bool dirty = false;
static uint32_t dirtyMs = 0;

static void load() {
  prefs.begin("segclock", false);
  s.mode = prefs.getUChar("mode", CM_NORMAL);
  s.level = prefs.getUChar("level", Cfg::DEFAULT_LEVEL);
  s.h12 = prefs.getBool("h12", false);
  s.leadZero = prefs.getBool("lead0", true);
  s.nightSched = prefs.getBool("night", DEFAULT_NIGHT_SCHEDULE != 0);
  s.autoOffset = prefs.getChar("autoOff", 0);
  prefs.end();
  if (s.mode >= CM_COUNT) s.mode = CM_NORMAL;
  if (s.level < 1 || s.level > Cfg::LEVELS) s.level = Cfg::DEFAULT_LEVEL;
  if (s.autoOffset < -Cfg::AUTO_OFFSET_MAX) s.autoOffset = -Cfg::AUTO_OFFSET_MAX;
  if (s.autoOffset > Cfg::AUTO_OFFSET_MAX) s.autoOffset = Cfg::AUTO_OFFSET_MAX;
}

static void save() {
  prefs.begin("segclock", false);
  prefs.putUChar("mode", s.mode);
  prefs.putUChar("level", s.level);
  prefs.putBool("h12", s.h12);
  prefs.putBool("lead0", s.leadZero);
  prefs.putBool("night", s.nightSched);
  prefs.putChar("autoOff", s.autoOffset);
  prefs.end();
  dirty = false;
}

static void touch() { dirty = true; dirtyMs = millis(); }

static void poll(uint32_t now) {
  if (dirty && (now - dirtyMs) >= Cfg::SETTINGS_SAVE_DELAY_MS) {
    save();
    Serial.println("[settings] saved");
  }
}

}
