#pragma once
#include <Arduino.h>
#include <math.h>
#include <string.h>
#include "driver/gpio.h"
#include "hw_config.h"
#include "font.h"

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  #define LEDC_API_V3 1
#else
  #define LEDC_API_V3 0
#endif

namespace Display {

static const uint8_t LEDC_CHANNEL = 0;
static uint16_t gammaLut[256];
static uint8_t frame[4] = {0, 0, 0, 0};
static bool dirty = true;
static uint32_t lastRefreshMs = 0;
static uint16_t duty = 0;
static bool pwmAttached = false;

static void shiftFrame() {
  digitalWrite(Pin::LATCH, LOW);
  for (int d = 3; d >= 0; --d) {
    shiftOut(Pin::DATA, Pin::CLK, MSBFIRST, frame[d]);
  }
  digitalWrite(Pin::LATCH, HIGH);
}

static void pwmWrite(uint16_t v) {
#if LEDC_API_V3
  ledcWrite(Pin::OE, v);
#else
  ledcWrite(LEDC_CHANNEL, v);
#endif
}

static void pwmAttach() {
#if LEDC_API_V3
  ledcAttach(Pin::OE, Cfg::PWM_FREQ_HZ, Cfg::PWM_BITS);
#else
  ledcSetup(LEDC_CHANNEL, Cfg::PWM_FREQ_HZ, Cfg::PWM_BITS);
  ledcAttachPin(Pin::OE, LEDC_CHANNEL);
#endif
  pwmAttached = true;
  pwmWrite(Cfg::PWM_MAX);
}

static void buildGamma() {
  for (int i = 0; i < 256; ++i) {
    gammaLut[i] = (uint16_t)(Cfg::MAX_DUTY * powf(i / 255.0f, Cfg::GAMMA) + 0.5f);
  }
}

static uint16_t dutyFromFraction(float f) {
  if (!(f > 0.0f)) return 0;
  if (f > 1.0f) f = 1.0f;
  float x = f * 255.0f;
  int i = (int)x;
  float fr = x - i;
  int j = i < 255 ? i + 1 : 255;
  float d = gammaLut[i] + (gammaLut[j] - gammaLut[i]) * fr;
  uint16_t r = (uint16_t)(d + 0.5f);
  if (r < Cfg::MIN_DUTY) r = Cfg::MIN_DUTY;
  if (r > Cfg::MAX_DUTY) r = Cfg::MAX_DUTY;
  return r;
}

static void begin() {
  pinMode(Pin::OE, OUTPUT);
  digitalWrite(Pin::OE, HIGH);
  pinMode(Pin::DATA, OUTPUT);
  pinMode(Pin::CLK, OUTPUT);
  pinMode(Pin::LATCH, OUTPUT);
  digitalWrite(Pin::CLK, LOW);
  digitalWrite(Pin::LATCH, LOW);
  memset(frame, 0, sizeof(frame));
  shiftFrame();
  buildGamma();
  pwmAttach();
  duty = 0;
  lastRefreshMs = millis();
  dirty = false;
}

static void setFrame(const uint8_t f[4]) {
  if (memcmp(frame, f, 4) != 0) { memcpy(frame, f, 4); dirty = true; }
}

static void setDuty(uint16_t d) {
  if (d > Cfg::PWM_MAX) d = Cfg::PWM_MAX;
  if (d != duty) { duty = d; if (pwmAttached) pwmWrite(Cfg::PWM_MAX - d); }
}

static void update(uint32_t now) {
  if (dirty || (now - lastRefreshMs) >= Cfg::DISPLAY_REFRESH_MS) {
    shiftFrame();
    dirty = false;
    lastRefreshMs = now;
  }
}

static void prepareForSleep() {
  memset(frame, 0, sizeof(frame));
  shiftFrame();
  if (pwmAttached) {
#if LEDC_API_V3
    ledcDetach(Pin::OE);
#else
    ledcDetachPin(Pin::OE);
#endif
    pwmAttached = false;
  }
  pinMode(Pin::OE, OUTPUT);
  digitalWrite(Pin::OE, HIGH);
  gpio_hold_en((gpio_num_t)Pin::OE);
}

}
