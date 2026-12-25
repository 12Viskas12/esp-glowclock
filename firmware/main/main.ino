#include <Arduino.h>
#include <math.h>
#include <string.h>
#include "hw_config.h"
#include "font.h"
#include "display.h"
#include "settings.h"
#include "rtc_time.h"
#include "input.h"
#include "power.h"

using Input::Event;

static const char *const MODE_NAMES[CM_COUNT] = {"NORMAL", "NIGHT", "AUTO", "SECONDS", "TEMPERATURE", "ECONOMY"};

enum EcState : uint8_t { EC_OFF = 0, EC_FADE_IN, EC_HOLD, EC_FADE_OUT };

static ClockMode activeMode = CM_NORMAL;
static EcState ecState = EC_OFF;
static uint32_t ecT0 = 0, ecOffSince = 0;
static bool ecMax = false;
static bool mainsOk = true;
static float dispF = -1.0f;
static uint32_t lastLoopMs = 0;

static float ldrBuf[5];
static uint8_t ldrIdx = 0, ldrFilled = 0;
static bool ldrInit = false;
static float ldrEma = 0, ldrApplied = 0, autoF = 0.5f;
static uint32_t lastLdrMs = 0;

enum MenuField : uint8_t { MF_HOUR = 0, MF_MIN, MF_H12, MF_LEAD, MF_NIGHT, MF_COUNT };
static struct {
  bool active; uint8_t field; int8_t hour, minute; bool h12, lead, night; uint32_t lastAct;
} menu = {false, 0, 0, 0, false, false, false, 0};

static struct { bool active; bool allPhase; uint8_t step; uint32_t t0; } selfTest = {false, false, 0, 0};
static const uint8_t SELFTEST_STEPS = 7 + 8 + 7 + 7;
static const char SEG_NAMES[] = "abcdefg";

static float levelF() { return Settings::s.level / (float)Cfg::LEVELS; }

static bool inNightWindow(const struct tm &t) {
  int h = t.tm_hour;
  if (Cfg::NIGHT_START_H > Cfg::NIGHT_END_H) return h >= Cfg::NIGHT_START_H || h < Cfg::NIGHT_END_H;
  return h >= Cfg::NIGHT_START_H && h < Cfg::NIGHT_END_H;
}

static ClockMode effectiveMode() {
  ClockMode m = activeMode;
  if ((m == CM_NORMAL || m == CM_AUTO) && Settings::s.nightSched && TK::timeValid &&
      inNightWindow(TK::localTm())) m = CM_NIGHT;
  return m;
}

static float slew(float cur, float tgt, float dt) {
  if (cur < 0.0f) return tgt;
  float step = Cfg::SLEW_F_PER_S * dt;
  if (tgt > cur) return fminf(cur + step, tgt);
  return fmaxf(cur - step, tgt);
}

static void ecStart(uint32_t now) {
  ecState = EC_FADE_IN; ecT0 = now; ecMax = false;
  Serial.println("[economy] fade in");
}
static void ecJumpFull(uint32_t now) {
  ecState = EC_HOLD; ecT0 = now; ecMax = Cfg::ECON_SECOND_PRESS_MAX;
  Serial.println("[economy] second press: full brightness");
}
static void ecHold(uint32_t now) { ecState = EC_HOLD; ecT0 = now; }

static void goToSleep() {
  Serial.println("[power] deep sleep");
  Display::prepareForSleep();
  Power::armAndSleep();
}

static float ecBrightness(uint32_t now) {
  float target = ecMax ? 1.0f : levelF();
  switch (ecState) {
    case EC_FADE_IN: return target * fminf(1.0f, (float)(now - ecT0) / Cfg::FADE_IN_MS);
    case EC_HOLD: return target;
    case EC_FADE_OUT: return target * (1.0f - fminf(1.0f, (float)(now - ecT0) / Cfg::FADE_OUT_MS));
    default: return 0.0f;
  }
}

static void economyTask(uint32_t now) {
  if (activeMode != CM_ECONOMY) return;
  if (menu.active) { ecState = EC_HOLD; ecT0 = now; return; }
  switch (ecState) {
    case EC_FADE_IN:
      if (now - ecT0 >= Cfg::FADE_IN_MS) { ecState = EC_HOLD; ecT0 = now; Serial.println("[economy] hold"); }
      break;
    case EC_HOLD:
      if (now - ecT0 >= Cfg::HOLD_MS) { ecState = EC_FADE_OUT; ecT0 = now; Serial.println("[economy] fade out"); }
      break;
    case EC_FADE_OUT:
      if (now - ecT0 >= Cfg::FADE_OUT_MS) { ecState = EC_OFF; ecOffSince = now; Serial.println("[economy] off"); }
      break;
    case EC_OFF:
      if (!mainsOk && (now - ecOffSince) >= Cfg::ECON_SLEEP_GRACE_MS) goToSleep();
      break;
  }
}

static void ldrUpdate(uint32_t now) {
  if ((now - lastLdrMs) < Cfg::LDR_SAMPLE_MS) return;
  lastLdrMs = now;
  ldrBuf[ldrIdx] = (float)analogRead(Pin::LDR);
  ldrIdx = (ldrIdx + 1) % 5;
  if (ldrFilled < 5) { ldrFilled++; if (ldrFilled < 5) return; }
  float t[5]; memcpy(t, ldrBuf, sizeof(t));
  for (int i = 1; i < 5; ++i) { float v = t[i]; int j = i - 1; while (j >= 0 && t[j] > v) { t[j + 1] = t[j]; --j; } t[j + 1] = v; }
  float med = t[2];
  if (!ldrInit) { ldrEma = ldrApplied = med; ldrInit = true; }
  else ldrEma += Cfg::LDR_EMA_ALPHA * (med - ldrEma);
  if (fabsf(ldrEma - ldrApplied) > Cfg::LDR_HYST_RAW) ldrApplied = ldrEma;
  float x = (ldrApplied - Cfg::LDR_DARK_RAW) / (Cfg::LDR_BRIGHT_RAW - Cfg::LDR_DARK_RAW);
  x = fminf(1.0f, fmaxf(0.0f, x));
  autoF = Cfg::AUTO_MIN_F + (1.0f - Cfg::AUTO_MIN_F) * x;
}

static void enterMenu(uint32_t now) {
  if (TK::timeValid) { const struct tm &t = TK::localTm(); menu.hour = t.tm_hour; menu.minute = t.tm_min; }
  else { menu.hour = 12; menu.minute = 0; }
  menu.h12 = Settings::s.h12; menu.lead = Settings::s.leadZero; menu.night = Settings::s.nightSched;
  menu.field = MF_HOUR; menu.active = true; menu.lastAct = now;
  Serial.println("[menu] time setting");
}

static void menuSave() {
  TK::setLocalTime(menu.hour, menu.minute);
  Settings::s.h12 = menu.h12; Settings::s.leadZero = menu.lead; Settings::s.nightSched = menu.night;
  Settings::touch();
  menu.active = false;
  Serial.println("[menu] saved");
}

static void menuEvent(const Event &e, uint32_t now) {
  if (e.btn == Input::B_MODE) {
    if (e.type == Input::EV_SHORT) {
      menu.lastAct = now;
      if (++menu.field >= MF_COUNT) menuSave();
    }
    return;
  }
  bool press = (e.type == Input::EV_PRESS);
  if (!press && e.type != Input::EV_REPEAT) return;
  int d = (e.btn == Input::B_UP) ? 1 : -1;
  menu.lastAct = now;
  switch (menu.field) {
    case MF_HOUR: menu.hour = (menu.hour + d + 24) % 24; break;
    case MF_MIN: menu.minute = (menu.minute + d + 60) % 60; break;
    case MF_H12: if (press) menu.h12 = !menu.h12; break;
    case MF_LEAD: if (press) menu.lead = !menu.lead; break;
    case MF_NIGHT: if (press) menu.night = !menu.night; break;
    default: break;
  }
}

static void menuTimeout(uint32_t now) {
  if (menu.active && (now - menu.lastAct) >= Cfg::MENU_TIMEOUT_MS) {
    menu.active = false;
    Serial.println("[menu] timeout, cancelled without saving");
  }
}

static void cycleMode() {
  Settings::s.mode = (Settings::s.mode + 1) % CM_COUNT;
  activeMode = (ClockMode)Settings::s.mode;
  if (activeMode == CM_ECONOMY) { ecState = EC_OFF; ecOffSince = millis(); }
  Settings::touch();
  Serial.printf("[mode] %s\n", MODE_NAMES[activeMode]);
}

static void stepBrightness(int d) {
  if (activeMode == CM_AUTO) {
    int v = Settings::s.autoOffset + d;
    if (v > Cfg::AUTO_OFFSET_MAX) v = Cfg::AUTO_OFFSET_MAX;
    if (v < -Cfg::AUTO_OFFSET_MAX) v = -Cfg::AUTO_OFFSET_MAX;
    Settings::s.autoOffset = (int8_t)v;
    Serial.printf("[brightness] auto offset %d\n", v);
  } else {
    int v = Settings::s.level + d;
    if (v > Cfg::LEVELS) v = Cfg::LEVELS;
    if (v < 1) v = 1;
    Settings::s.level = (uint8_t)v;
    Serial.printf("[brightness] level %d/%d\n", v, Cfg::LEVELS);
  }
  Settings::touch();
}

static void handleEvent(const Event &e, uint32_t now) {
  if (selfTest.active) return;

  if (activeMode == CM_ECONOMY && !menu.active && e.type == Input::EV_PRESS &&
      !(mainsOk && e.btn == Input::B_MODE)) {
    if (ecState == EC_OFF) { ecStart(now); Input::swallow(e.btn); return; }
    if (ecState == EC_FADE_IN) { ecJumpFull(now); Input::swallow(e.btn); return; }
    ecHold(now);
  }
  if (menu.active) { menuEvent(e, now); return; }

  switch (e.btn) {
    case Input::B_MODE:
      if (e.type == Input::EV_SHORT) { if (mainsOk) cycleMode(); }
      else if (e.type == Input::EV_LONG) enterMenu(now);
      break;
    case Input::B_UP:
    case Input::B_DOWN:
      if (e.type == Input::EV_PRESS || e.type == Input::EV_REPEAT)
        stepBrightness(e.btn == Input::B_UP ? +1 : -1);
      break;
    default: break;
  }
}

static void powerTask(uint32_t now) {
  Power::Event pe = Power::poll(now);
  mainsOk = Power::present();
  if (pe == Power::PW_LOST) {
    Serial.println("[power] mains LOST -> economy");
    if (activeMode != CM_ECONOMY) {
      activeMode = CM_ECONOMY;
      if (menu.active) { ecState = EC_HOLD; ecT0 = now; } else { ecState = EC_OFF; ecOffSince = now; }
    }
  } else if (pe == Power::PW_RESTORED) {
    activeMode = (ClockMode)Settings::s.mode;
    Serial.printf("[power] mains back -> %s\n", MODE_NAMES[activeMode]);
  }
}

static void selfTestAnnounce() {
  uint8_t s = selfTest.step, digit, bit;
  if (s < 7) { digit = 0; bit = s; }
  else if (s < 15) { digit = 1; bit = s - 7; }
  else if (s < 22) { digit = 2; bit = s - 15; }
  else { digit = 3; bit = s - 22; }
  if (bit < 7) Serial.printf("[selftest] %u/%u digit %u segment %c\n", s + 1, SELFTEST_STEPS, digit + 1, SEG_NAMES[bit]);
  else Serial.printf("[selftest] %u/%u colon\n", s + 1, SELFTEST_STEPS);
}

static void selfTestFrame(uint8_t fr[4]) {
  memset(fr, 0, 4);
  if (selfTest.allPhase) {
    for (int i = 0; i < 4; ++i) fr[i] = 0x7F;
    fr[1] |= Font::COLON;
    return;
  }
  uint8_t s = selfTest.step, digit, bit;
  if (s < 7) { digit = 0; bit = s; }
  else if (s < 15) { digit = 1; bit = s - 7; }
  else if (s < 22) { digit = 2; bit = s - 15; }
  else { digit = 3; bit = s - 22; }
  fr[digit] = (uint8_t)(1u << bit);
}

static void selfTestTask(uint32_t now) {
  if (!selfTest.active) return;
  if (!selfTest.allPhase) {
    if ((now - selfTest.t0) >= Cfg::SELFTEST_STEP_MS) {
      selfTest.t0 = now;
      if (++selfTest.step >= SELFTEST_STEPS) { selfTest.allPhase = true; Serial.println("[selftest] all on"); }
      else selfTestAnnounce();
    }
  } else if ((now - selfTest.t0) >= Cfg::SELFTEST_ALL_MS) {
    selfTest.active = false;
    Input::clear();
    Serial.println("[selftest] done");
  }
}

static void composeHM(uint8_t fr[4], int hi, int lo, bool lead0, bool colon) {
  fr[0] = (hi >= 10) ? Font::digit(hi / 10) : (lead0 ? Font::digit(0) : Font::glyph(Font::GL_BLANK));
  fr[1] = Font::digit(hi % 10);
  fr[2] = Font::digit(lo / 10);
  fr[3] = Font::digit(lo % 10);
  if (colon) fr[1] |= Font::COLON;
}

static void composeTemp(uint8_t fr[4], float t) {
  if (isnan(t)) { for (int i = 0; i < 4; ++i) fr[i] = Font::glyph(Font::GL_DASH); return; }
  int v = (int)lroundf(t);
  if (v > 99) v = 99;
  if (v < -9) v = -9;
  if (v < 0) { fr[0] = Font::glyph(Font::GL_DASH); fr[1] = Font::digit(-v); }
  else { fr[0] = v >= 10 ? Font::digit(v / 10) : Font::glyph(Font::GL_BLANK); fr[1] = Font::digit(v % 10); }
  fr[2] = Font::glyph(Font::GL_DEGREE);
  fr[3] = Font::glyph(Font::GL_C);
}

static int hourForDisplay(int h24, bool h12) {
  if (!h12) return h24;
  int h = h24 % 12;
  return h == 0 ? 12 : h;
}

static void composeMenu(uint8_t fr[4], uint32_t now) {
  bool on = ((now / 500) % 2) == 0;
  memset(fr, 0, 4);
  switch (menu.field) {
    case MF_HOUR:
      composeHM(fr, menu.hour, menu.minute, true, true);
      if (!on) { fr[0] = 0; fr[1] &= Font::COLON; }
      break;
    case MF_MIN:
      composeHM(fr, menu.hour, menu.minute, true, true);
      if (!on) { fr[2] = 0; fr[3] = 0; }
      break;
    case MF_H12:
      fr[2] = Font::digit(menu.h12 ? 1 : 2);
      fr[3] = Font::digit(menu.h12 ? 2 : 4);
      if (!on) { fr[2] = 0; fr[3] = 0; }
      break;
    case MF_LEAD:
      composeHM(fr, 1, 0, menu.lead, true);
      if (!on) { fr[0] = 0; fr[1] &= Font::COLON; }
      break;
    case MF_NIGHT:
      fr[0] = Font::glyph(Font::GL_DASH); fr[1] = Font::glyph(Font::GL_DASH);
      fr[3] = Font::digit(menu.night ? 1 : 0);
      if (!on) fr[3] = 0;
      break;
    default: break;
  }
}

static void renderAndShow(uint32_t now, float dt) {
  uint8_t fr[4] = {0, 0, 0, 0};

  if (selfTest.active) {
    selfTestFrame(fr);
    Display::setFrame(fr);
    Display::setDuty(Display::dutyFromFraction(Cfg::SELFTEST_F));
    return;
  }

  ClockMode m = effectiveMode();
  bool econ = (activeMode == CM_ECONOMY) && !menu.active;
  if (econ && ecState == EC_OFF) {
    Display::setFrame(fr);
    Display::setDuty(0);
    dispF = 0.0f;
    return;
  }

  float target;
  if (menu.active) target = levelF();
  else switch (m) {
    case CM_NIGHT: target = Cfg::NIGHT_F; break;
    case CM_AUTO:
      target = fminf(1.0f, fmaxf(Cfg::AUTO_MIN_F, autoF + Settings::s.autoOffset * Cfg::AUTO_OFFSET_STEP));
      break;
    case CM_ECONOMY: target = ecBrightness(now); break;
    default: target = levelF(); break;
  }
  if (econ) dispF = target; else dispF = slew(dispF, target, dt);
  Display::setDuty(Display::dutyFromFraction(dispF));

  bool colonBlink = TK::colonPhase(now);
  if (menu.active) {
    composeMenu(fr, now);
  } else if (!TK::timeValid && m != CM_TEMP) {
    if (colonBlink) {
      for (int i = 0; i < 4; ++i) fr[i] = Font::glyph(Font::GL_DASH);
      fr[1] |= Font::COLON;
    }
  } else {
    const struct tm &t = TK::localTm();
    switch (m) {
      case CM_NIGHT: composeHM(fr, hourForDisplay(t.tm_hour, Settings::s.h12), t.tm_min, Settings::s.leadZero, true); break;
      case CM_SECONDS: composeHM(fr, t.tm_min, t.tm_sec, true, colonBlink); break;
      case CM_TEMP: composeTemp(fr, TK::tempC); break;
      default: composeHM(fr, hourForDisplay(t.tm_hour, Settings::s.h12), t.tm_min, Settings::s.leadZero, colonBlink); break;
    }
  }
  Display::setFrame(fr);
}

void setup() {
  Serial.begin(115200);
#if defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);
#endif

  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER) {
    pinMode(Pin::MAINS, INPUT);
    bool allHigh = true;
    for (int i = 0; i < 5; ++i) { if (digitalRead(Pin::MAINS) != HIGH) allHigh = false; delay(10); }
    if (!allHigh) Power::armAndSleep();
  }
  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();

  Power::releaseHolds();
  Display::begin();
  Settings::load();

  pinMode(Pin::BTN_UP, INPUT_PULLUP);
  pinMode(Pin::BTN_DOWN, INPUT_PULLUP);
  delay(20);
  bool wantSelfTest = (digitalRead(Pin::BTN_UP) == LOW) && (digitalRead(Pin::BTN_DOWN) == LOW);

  Input::begin();
  Power::begin();
  TK::begin();

  uint32_t now = millis();
  lastLoopMs = now;
  mainsOk = Power::present();
  if (!mainsOk) {
    activeMode = CM_ECONOMY;
    ecStart(now);
    Serial.printf("[boot] battery, wake cause %d\n", (int)cause);
  } else {
    activeMode = (ClockMode)Settings::s.mode;
    ecState = EC_OFF; ecOffSince = now;
    Serial.printf("[boot] mains, mode %s\n", MODE_NAMES[activeMode]);
  }

  if (wantSelfTest) {
    selfTest.active = true; selfTest.allPhase = false; selfTest.step = 0; selfTest.t0 = now;
    Serial.println("[selftest] start");
    selfTestAnnounce();
  }
}

void loop() {
  uint32_t now = millis();
  float dt = (now - lastLoopMs) / 1000.0f;
  if (dt > 0.1f) dt = 0.1f;
  lastLoopMs = now;

  Input::poll(now);
  Event e;
  while (Input::pop(e)) handleEvent(e, now);

  powerTask(now);
  TK::poll(now, mainsOk);
  ldrUpdate(now);
  selfTestTask(now);
  menuTimeout(now);
  economyTask(now);
  Settings::poll(now);

  renderAndShow(now, dt);
  Display::update(now);

  delay(1);
}
