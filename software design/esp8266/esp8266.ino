/*
    Copyright (C) 2017 Clément Ronzon

    This file is part of SolarWaterHeaterMonitor.

    SolarWaterHeaterMonitor is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    SolarWaterHeaterMonitor is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with SolarWaterHeaterMonitor.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <memory>
#include <ESP8266WiFi.h>          // https://github.com/esp8266/Arduino/
#include <Wire.h>                 // https://github.com/esp8266/Arduino/
#include <Ticker.h>               // https://github.com/esp8266/Arduino/
extern "C" {
#include <user_interface.h>       // system_deep_sleep(), callable from a timer callback
}
#include "structures.h"           // https://github.com/ClemRz/Introduction-to-IoT#use-structures
#include "HTTPSRedirect.h"        // https://github.com/electronicsguy/HTTPSRedirect

#if __has_include("secrets.h")
#include "secrets.h"              // SSID, PASSWORD, SCRIPT_ID (gitignored)
#else
#error "Missing secrets.h: copy secrets.h.example to secrets.h and fill in your values"
#endif

// General
#define MICROSEC                  1000000L
#define MILLISEC                  1000L
#define SEC                       1L
#define MINUTE                    (long) 60L*SEC
#define HOUR                      (long) 60L*MINUTE

// Debug
#define DEBUG                     0               // 1: log to Serial (slower cycle, more power)

// Polling (seconds)
#define DEFAULT_POLLING_RATE      5L*MINUTE       // Used until the server sends a valid rate
#define MIN_POLLING_RATE          10L*SEC         // Lower bound for a server-supplied rate
#define FAILURE_BACKOFF_MIN       1L*MINUTE       // First retry delay after a failure
#define FAILURE_BACKOFF_MAX       1L*HOUR         // Retry delay cap after repeated failures
#define MAX_AWAKE_TIME            90L*SEC         // Past this, the cycle counts as failed and the chip sleeps

// I2C
#define SLAVE_I2C_ADDRESS         0x09

// Pins
#define SDA                       4               // I2C data
#define SCL                       5               // I2C clock
#define SLAVE_PING                12              // Connected to slave input pin

// HTTPS parameters
#define HTTPS_PORT                443
#define HOST                      "script.google.com"
#define URL                       "https://" HOST "/macros/s/" SCRIPT_ID "/exec"
#define MAX_SLAVE_ATTEMPTS        3
#define MAX_HTTPS_ATTEMPTS        5
#define WIFI_TIMEOUT              10000 //ms, full connect (scan + association + DHCP)
#define WIFI_FAST_TIMEOUT         3000  //ms, connect to the cached BSSID and channel
#define WIFI_POLL_DELAY           10    //ms
#define HTTPS_REINTENT_DELAY      2*SEC
#define SLAVE_REINTENT_DELAY      1*SEC

// Global variables
Readings _readings;
HTTPSRedirect* _client = nullptr;
RtcState _state;
Ticker _awakeTimer;
volatile bool _awakeTimedOut = false;
long _timedOutSleepSeconds = 0;

void setup() {
  armAwakeTimeout();              // First, so no hang below can keep the chip awake for good
  radioOff();                     // The radio stays off until the upload
#if DEBUG
  initSerial();
#endif
  loadState();
  initI2C();
  initSlave();
  pingSlave();
  if (!requestReadings()) onFailure();
  if (!initWiFi()) onFailure();
}

void loop() {
  long rate;
  if (httpsPost(&rate)) {
    onSuccess(rate);
  } else {
    onFailure();
  }
}
