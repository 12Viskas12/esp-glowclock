#pragma once
#include <Arduino.h>
#include "hw_config.h"

namespace Input {

enum Button : uint8_t { B_MODE = 0, B_UP = 1, B_DOWN = 2, B_COUNT = 3 };
enum EvType : uint8_t { EV_NONE = 0, EV_PRESS, EV_SHORT, EV_LONG, EV_REPEAT };
struct Event { EvType type; Button btn; };

struct Btn {
  uint8_t pin;
  bool raw, stable;
  uint32_t changeMs, pressMs, lastRepeatMs;
  bool longFired, swallow;
};

static Btn btns[B_COUNT] = {
  {Pin::BTN_MODE, false, false, 0, 0, 0, false, false},
  {Pin::BTN_UP, false, false, 0, 0, 0, false, false},
  {Pin::BTN_DOWN, false, false, 0, 0, 0, false, false},
};

static const uint8_t QSIZE = 8;
static Event q[QSIZE];
static uint8_t qHead = 0, qTail = 0;

static void push(EvType t, Button b) {
  uint8_t next = (qHead + 1) % QSIZE;
  if (next == qTail) return;
  q[qHead].type = t; q[qHead].btn = b; qHead = next;
}

static bool pop(Event &e) {
  if (qHead == qTail) return false;
  e = q[qTail]; qTail = (qTail + 1) % QSIZE; return true;
}

static void clear() { qHead = qTail = 0; }

static void begin() {
  for (uint8_t i = 0; i < B_COUNT; ++i) pinMode(btns[i].pin, INPUT_PULLUP);
  delay(5);
  for (uint8_t i = 0; i < B_COUNT; ++i) {
    bool p = digitalRead(btns[i].pin) == LOW;
    btns[i].raw = btns[i].stable = p;
    btns[i].changeMs = millis();
    if (p) { btns[i].longFired = true; btns[i].swallow = true; }
  }
}

static bool isDown(Button b) { return btns[b].stable; }
static void swallow(Button b) { btns[b].swallow = true; }

static void poll(uint32_t now) {
  for (uint8_t i = 0; i < B_COUNT; ++i) {
    Btn &b = btns[i];
    Button id = (Button)i;
    bool rawP = digitalRead(b.pin) == LOW;
    if (rawP != b.raw) { b.raw = rawP; b.changeMs = now; }
    if (b.raw != b.stable && (now - b.changeMs) >= Cfg::DEBOUNCE_MS) {
      b.stable = b.raw;
      if (b.stable) {
        b.pressMs = now; b.lastRepeatMs = now; b.longFired = false; b.swallow = false;
        push(EV_PRESS, id);
      } else {
        if (!b.longFired && !b.swallow) push(EV_SHORT, id);
      }
    }
    if (b.stable) {
      if (id == B_MODE) {
        if (!b.longFired && (now - b.pressMs) >= Cfg::LONG_PRESS_MS) {
          b.longFired = true;
          if (!b.swallow) push(EV_LONG, id);
        }
      } else if (!b.swallow && (now - b.pressMs) >= Cfg::REPEAT_DELAY_MS &&
                 (now - b.lastRepeatMs) >= Cfg::REPEAT_MS) {
        b.lastRepeatMs = now;
        push(EV_REPEAT, id);
      }
    }
  }
}

}
