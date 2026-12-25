#pragma once
#include <Arduino.h>

#if __has_include("config.h")
  #include "config.h"
#else
  #include "config.example.h"
#endif

#ifndef WIFI_SSID
  #define WIFI_SSID ""
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD ""
#endif
#ifndef TZ_STRING
  #define TZ_STRING "EET-2EEST,M3.5.0/3,M10.5.0/4"
#endif
#ifndef NTP_SERVER
  #define NTP_SERVER "pool.ntp.org"
#endif
#ifndef MAX_DUTY_PERCENT
  #define MAX_DUTY_PERCENT 85
#endif
#ifndef DEFAULT_NIGHT_SCHEDULE
  #define DEFAULT_NIGHT_SCHEDULE 0
#endif

namespace Pin {
  constexpr uint8_t DATA = 10;
  constexpr uint8_t CLK = 20;
  constexpr uint8_t LATCH = 21;
  constexpr uint8_t OE = 8;
  constexpr uint8_t I2C_SDA = 6;
  constexpr uint8_t I2C_SCL = 7;
  constexpr uint8_t LDR = 4;
  constexpr uint8_t MAINS = 5;
  constexpr uint8_t BTN_MODE = 0;
  constexpr uint8_t BTN_UP = 1;
  constexpr uint8_t BTN_DOWN = 3;
}

namespace Cfg {
  constexpr uint32_t PWM_FREQ_HZ = 4000;
  constexpr uint8_t PWM_BITS = 10;
  constexpr uint16_t PWM_MAX = (1u << PWM_BITS) - 1;
  constexpr uint16_t MAX_DUTY = (uint32_t)PWM_MAX * MAX_DUTY_PERCENT / 100;
  constexpr uint16_t MIN_DUTY = 3;
  constexpr float GAMMA = 2.2f;
  constexpr uint8_t LEVELS = 10;
  constexpr uint8_t DEFAULT_LEVEL = 6;
  constexpr float NIGHT_F = 1.0f / LEVELS;
  constexpr float SLEW_F_PER_S = 0.8f;
  constexpr uint32_t DISPLAY_REFRESH_MS = 500;

  constexpr uint32_t DEBOUNCE_MS = 30;
  constexpr uint32_t LONG_PRESS_MS = 2000;
  constexpr uint32_t REPEAT_DELAY_MS = 500;
  constexpr uint32_t REPEAT_MS = 150;

  constexpr uint32_t RTC_POLL_MS = 40;
  constexpr uint32_t TEMP_POLL_MS = 5000;
  constexpr uint32_t MIN_VALID_EPOCH = 1700000000UL;
  constexpr uint32_t SYNC_INTERVAL_MS = 24UL * 3600UL * 1000UL;
  constexpr uint32_t SYNC_RETRY_MS = 10UL * 60UL * 1000UL;
  constexpr uint32_t WIFI_TIMEOUT_MS = 15000;
  constexpr uint32_t NTP_TIMEOUT_MS = 10000;
  constexpr uint8_t NIGHT_START_H = 23;
  constexpr uint8_t NIGHT_END_H = 7;

  constexpr uint32_t LDR_SAMPLE_MS = 50;
  constexpr float LDR_EMA_ALPHA = 0.05f;
  constexpr float LDR_HYST_RAW = 120.0f;
  constexpr float LDR_DARK_RAW = 200.0f;
  constexpr float LDR_BRIGHT_RAW = 2800.0f;
  constexpr float AUTO_MIN_F = 0.10f;
  constexpr float AUTO_OFFSET_STEP = 0.06f;
  constexpr int8_t AUTO_OFFSET_MAX = 5;

  constexpr uint32_t FADE_IN_MS = 10000;
  constexpr uint32_t HOLD_MS = 10000;
  constexpr uint32_t FADE_OUT_MS = 15000;
  constexpr uint32_t ECON_SLEEP_GRACE_MS= 2000;
  constexpr bool ECON_SECOND_PRESS_MAX = false;
  constexpr uint32_t MAINS_DEBOUNCE_MS = 2000;
  constexpr uint32_t SLEEP_POLL_WAKE_S = 30;

  constexpr uint32_t MENU_TIMEOUT_MS = 30000;
  constexpr uint32_t SETTINGS_SAVE_DELAY_MS = 2000;
  constexpr uint32_t SELFTEST_STEP_MS = 400;
  constexpr uint32_t SELFTEST_ALL_MS = 3000;
  constexpr float SELFTEST_F = 0.5f;
}
