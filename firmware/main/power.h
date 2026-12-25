#pragma once
#include <Arduino.h>
#include "driver/gpio.h"
#include "esp_sleep.h"
#include "hw_config.h"

namespace Power {

enum Event : uint8_t { PW_NONE = 0, PW_LOST, PW_RESTORED };

static bool stable = true;
static bool candidate = true;
static uint32_t candSince = 0;

static const uint8_t WAKE_PINS[3] = {Pin::BTN_MODE, Pin::BTN_UP, Pin::BTN_DOWN};

static void begin() {
  pinMode(Pin::MAINS, INPUT);
  stable = candidate = (digitalRead(Pin::MAINS) == HIGH);
  candSince = millis();
}

static bool present() { return stable; }

static Event poll(uint32_t now) {
  bool raw = (digitalRead(Pin::MAINS) == HIGH);
  if (raw != candidate) { candidate = raw; candSince = now; }
  if (candidate != stable && (now - candSince) >= Cfg::MAINS_DEBOUNCE_MS) {
    stable = candidate;
    return stable ? PW_RESTORED : PW_LOST;
  }
  return PW_NONE;
}

static void releaseHolds() {
  gpio_deep_sleep_hold_dis();
  gpio_hold_dis((gpio_num_t)Pin::OE);
  for (uint8_t i = 0; i < 3; ++i) gpio_hold_dis((gpio_num_t)WAKE_PINS[i]);
}

static void armAndSleep() {
  uint64_t mask = 0;
  for (uint8_t i = 0; i < 3; ++i) {
    gpio_num_t g = (gpio_num_t)WAKE_PINS[i];
    gpio_pullup_en(g);
    gpio_pulldown_dis(g);
    gpio_hold_en(g);
    mask |= (1ULL << WAKE_PINS[i]);
  }
  gpio_hold_en((gpio_num_t)Pin::OE);
  gpio_deep_sleep_hold_en();
  esp_deep_sleep_enable_gpio_wakeup(mask, ESP_GPIO_WAKEUP_GPIO_LOW);
  if (Cfg::SLEEP_POLL_WAKE_S > 0) {
    esp_sleep_enable_timer_wakeup((uint64_t)Cfg::SLEEP_POLL_WAKE_S * 1000000ULL);
  }
  esp_deep_sleep_start();
}

}
