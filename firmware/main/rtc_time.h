#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <RTClib.h>
#include <WiFi.h>
#include <time.h>
#include <sys/time.h>
#include <esp_sntp.h>
#include "hw_config.h"

namespace TK {

static RTC_DS3231 rtc;
static bool rtcPresent = false;
static bool timeValid = false;
static uint32_t utcNow = 0;
static uint32_t lastPollMs = 0;
static uint8_t lastSec = 255;
static uint32_t secStartMs = 0;
static float tempC = NAN;
static uint32_t lastTempMs = 0;
static struct tm cachedTm;
static uint32_t cachedFor = 0xFFFFFFFFUL;

static volatile uint8_t syncState = 0;
static volatile uint32_t syncEpoch = 0;
static volatile bool syncAbort = false;
static volatile bool ntpGot = false;
static bool everSynced = false, attempted = false;
static uint32_t lastSyncOkMs = 0, lastAttemptMs = 0;

static void applyTimezone() { setenv("TZ", TZ_STRING, 1); tzset(); }

static bool wifiConfigured() { return WIFI_SSID[0] != '\0'; }

static void writeUtc(uint32_t t) {
  if (rtcPresent) {
    rtc.adjust(DateTime(t));
  } else {
    struct timeval tv; tv.tv_sec = (time_t)t; tv.tv_usec = 0;
    settimeofday(&tv, nullptr);
  }
  utcNow = t; timeValid = true;
  lastSec = (uint8_t)(t % 60); secStartMs = millis();
  cachedFor = 0xFFFFFFFFUL;
}

static void begin() {
  Wire.begin(Pin::I2C_SDA, Pin::I2C_SCL);
  Wire.setClock(400000);
  Wire.setTimeOut(5);
  applyTimezone();
  rtcPresent = rtc.begin(&Wire);
  if (rtcPresent) {
    utcNow = rtc.now().unixtime();
    timeValid = !rtc.lostPower() && utcNow > Cfg::MIN_VALID_EPOCH;
    tempC = rtc.getTemperature();
    Serial.printf("[time] DS3231 found, %s\n", timeValid ? "time valid" : "TIME LOST (oscillator stopped)");
  } else {
    Serial.println("[time] ERROR: DS3231 not found on I2C");
  }
  secStartMs = millis();
}

static void ntpCallback(struct timeval *tv) { ntpGot = true; }

static void syncTask(void *) {
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - t0) < Cfg::WIFI_TIMEOUT_MS && !syncAbort) {
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
  bool ok = false;
  if (WiFi.status() == WL_CONNECTED && !syncAbort) {
    ntpGot = false;
    sntp_set_time_sync_notification_cb(ntpCallback);
    configTime(0, 0, NTP_SERVER);
    t0 = millis();
    while (!ntpGot && (millis() - t0) < Cfg::NTP_TIMEOUT_MS && !syncAbort) {
      vTaskDelay(100 / portTICK_PERIOD_MS);
    }
    if (ntpGot) {
      time_t t = time(nullptr);
      if ((uint32_t)t > Cfg::MIN_VALID_EPOCH) { syncEpoch = (uint32_t)t; ok = true; }
    }
  }
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
  syncState = ok ? 2 : 3;
  vTaskDelete(NULL);
}

static void startSync(uint32_t now) {
  syncAbort = false; syncState = 1; attempted = true; lastAttemptMs = now;
  Serial.println("[time] Wi-Fi/NTP sync started");
  xTaskCreate(syncTask, "ntpsync", 8192, nullptr, 1, nullptr);
}

static void pollSync(uint32_t now, bool mainsPresent) {
  if (syncState == 2) {
    writeUtc(syncEpoch);
    syncState = 0; everSynced = true; lastSyncOkMs = now;
    applyTimezone();
    Serial.printf("[time] NTP ok, RTC set to UTC %lu\n", (unsigned long)syncEpoch);
  } else if (syncState == 3) {
    syncState = 0;
    Serial.println("[time] NTP sync failed, will retry later");
  }
  if (syncState == 1) { if (!mainsPresent) syncAbort = true; return; }
  if (!mainsPresent || !wifiConfigured()) return;
  bool due;
  if (everSynced) due = (now - lastSyncOkMs) >= Cfg::SYNC_INTERVAL_MS && (now - lastAttemptMs) >= Cfg::SYNC_RETRY_MS;
  else due = !attempted || (now - lastAttemptMs) >= Cfg::SYNC_RETRY_MS;
  if (due) startSync(now);
}

static void poll(uint32_t now, bool mainsPresent) {
  if ((now - lastPollMs) >= Cfg::RTC_POLL_MS) {
    lastPollMs = now;
    uint32_t t; uint8_t sec;
    if (rtcPresent) { DateTime dt = rtc.now(); t = dt.unixtime(); sec = dt.second(); }
    else { t = (uint32_t)time(nullptr); sec = (uint8_t)(t % 60); if (t > Cfg::MIN_VALID_EPOCH) timeValid = true; }
    if (sec != lastSec) { lastSec = sec; secStartMs = now; }
    utcNow = t;
  }
  if (rtcPresent && (now - lastTempMs) >= Cfg::TEMP_POLL_MS) {
    lastTempMs = now;
    tempC = rtc.getTemperature();
  }
  pollSync(now, mainsPresent);
}

static bool colonPhase(uint32_t now) { return (now - secStartMs) < 500; }

static const struct tm &localTm() {
  if (utcNow != cachedFor) { time_t t = (time_t)utcNow; localtime_r(&t, &cachedTm); cachedFor = utcNow; }
  return cachedTm;
}

static void setLocalTime(int hour, int minute) {
  struct tm tmv = localTm();
  tmv.tm_hour = hour; tmv.tm_min = minute; tmv.tm_sec = 0; tmv.tm_isdst = -1;
  time_t t = mktime(&tmv);
  writeUtc((uint32_t)t);
  Serial.printf("[time] set by user to %02d:%02d local\n", hour, minute);
}

}
