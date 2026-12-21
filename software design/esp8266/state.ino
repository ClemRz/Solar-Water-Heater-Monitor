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

// Polling state kept in RTC user memory so it survives deep sleep.

#define RTC_STATE_OFFSET          0               // In 4-byte blocks
#define RTC_STATE_MAGIC           0x53574831UL    // "SWH1"
#define MAX_BACKOFF_SHIFT         16

uint32_t stateChecksum(const RtcState& s) {
  return (s.magic ^ s.pollingRate ^ s.failures) * 2654435761UL + 0x9E3779B9UL;
}

void saveState(void) {
  _state.magic = RTC_STATE_MAGIC;
  _state.checksum = stateChecksum(_state);
  ESP.rtcUserMemoryWrite(RTC_STATE_OFFSET, (uint32_t*) &_state, sizeof(_state));
}

// Loads the state; resets it to defaults after a power-on or if RTC memory is corrupt.
void loadState(void) {
  bool valid = ESP.rtcUserMemoryRead(RTC_STATE_OFFSET, (uint32_t*) &_state, sizeof(_state))
    && _state.magic == RTC_STATE_MAGIC
    && _state.checksum == stateChecksum(_state)
    && _state.pollingRate > 0;
  if (!valid) {
    _state.pollingRate = DEFAULT_POLLING_RATE;
    _state.failures = 0;
  }
#if DEBUG
  Serial.print(valid ? F("RTC state restored") : F("RTC state reset"));
  Serial.print(F(": rate=")); Serial.print(_state.pollingRate);
  Serial.print(F("s, failures=")); Serial.println(_state.failures);
#endif
}

// Sleep time after the given number of consecutive failures (>= 1):
// the normal rate, or an exponential backoff (1 min, 2, 4... capped at FAILURE_BACKOFF_MAX) if longer.
long failureSleepSeconds(uint32_t failures, long pollingRate) {
  uint32_t shift = min(failures - 1, (uint32_t) MAX_BACKOFF_SHIFT);
  long backoff = min((long) FAILURE_BACKOFF_MIN << shift, (long) FAILURE_BACKOFF_MAX);
  return max(pollingRate, backoff);
}

// Counts one more failed cycle and returns how long to sleep before the next one.
long recordFailure(void) {
  if (_state.failures < UINT32_MAX) _state.failures++;
  saveState();
  return failureSleepSeconds(_state.failures, _state.pollingRate);
}

// Called once the cycle's outcome is known. Stops the awake timeout or, if it already fired
// (its failure recorded and its sleep scheduled), finishes that sleep instead.
void disarmAwakeTimeout(void) {
  _awakeTimer.detach();
  if (_awakeTimedOut) deepSleepSeconds(_timedOutSleepSeconds);
}

void onSuccess(long rate) {
  disarmAwakeTimeout();
  _state.pollingRate = rate;
  _state.failures = 0;
  saveState();
  deepSleepSeconds(rate);
}

void onFailure(void) {
  disarmAwakeTimeout();
  long seconds = recordFailure();
#if DEBUG
  Serial.print(F("Cycle failed (")); Serial.print(_state.failures); Serial.println(F(" in a row)."));
#endif
  deepSleepSeconds(seconds);
}

// Awake timeout. Every wake is a fresh boot, so the chip only stops reporting for good if a
// cycle never reaches deep sleep. That happens when the network drops mid-request (e.g. the
// router resets its connections as the Internet comes back): HTTPSRedirect then retries empty
// reads forever (getResponseStatus() never checks connected()). This timer turns any such
// hang into an ordinary failed cycle, with the usual backoff.

// Runs as a timer callback in the system context, where delay(), yield() and ESP.deepSleep()
// (which suspends the loop task) are not allowed. The SDK calls below only schedule the sleep;
// it starts as soon as the callback returns.
void onAwakeTimeout(void) {
  _awakeTimedOut = true;
  _timedOutSleepSeconds = clampSleepSeconds(recordFailure());
#if DEBUG
  Serial.print(F("Awake for over ")); Serial.print(MAX_AWAKE_TIME);
  Serial.print(F("s (")); Serial.print(_state.failures);
  Serial.print(F(" failures in a row), sleeping for ")); Serial.print(_timedOutSleepSeconds); Serial.println(F("s."));
#endif
  system_deep_sleep_set_option(WAKE_RF_DEFAULT);
  system_deep_sleep((uint64_t) _timedOutSleepSeconds * (uint64_t) MICROSEC);
}

void armAwakeTimeout(void) {
  _awakeTimer.once_ms(MAX_AWAKE_TIME * MILLISEC, onAwakeTimeout);
}

// Last access point, kept in its own RTC slot so the next wake can connect without a scan.
// Only state.ino uses the RtcWiFi type: the Arduino builder declares function prototypes
// before this file's definitions, so no function signature may mention it.

#define RTC_WIFI_OFFSET           32              // In 4-byte blocks, well past RtcState
#define RTC_WIFI_MAGIC            0x53574857UL    // "SWHW"

typedef struct {
  uint32_t magic;
  uint8_t bssid[WL_MAC_ADDR_LENGTH];
  uint8_t channel;
  uint8_t reserved;
  uint32_t checksum;
} RtcWiFi;

RtcWiFi _wifiCache;

uint32_t wifiCacheChecksum(void) {
  const uint8_t* bytes = (const uint8_t*) &_wifiCache;
  uint32_t hash = 2166136261UL;                   // FNV-1a over every byte before the checksum
  for (size_t i = 0; i < offsetof(RtcWiFi, checksum); i++) {
    hash = (hash ^ bytes[i]) * 16777619UL;
  }
  return hash;
}

// Returns false (and leaves the outputs untouched) if nothing valid is cached.
bool loadWiFiCache(uint8_t* bssid, int32_t* channel) {
  bool valid = ESP.rtcUserMemoryRead(RTC_WIFI_OFFSET, (uint32_t*) &_wifiCache, sizeof(_wifiCache))
    && _wifiCache.magic == RTC_WIFI_MAGIC
    && _wifiCache.checksum == wifiCacheChecksum()
    && _wifiCache.channel >= 1 && _wifiCache.channel <= 14;
  if (valid) {
    memcpy(bssid, _wifiCache.bssid, WL_MAC_ADDR_LENGTH);
    *channel = _wifiCache.channel;
  }
  return valid;
}

void saveWiFiCache(const uint8_t* bssid, int32_t channel) {
  if (bssid == nullptr || channel < 1 || channel > 14) return;
  _wifiCache.magic = RTC_WIFI_MAGIC;
  memcpy(_wifiCache.bssid, bssid, WL_MAC_ADDR_LENGTH);
  _wifiCache.channel = (uint8_t) channel;
  _wifiCache.reserved = 0;
  _wifiCache.checksum = wifiCacheChecksum();
  ESP.rtcUserMemoryWrite(RTC_WIFI_OFFSET, (uint32_t*) &_wifiCache, sizeof(_wifiCache));
}

// Forces a full connect (with a scan) on the next wake.
void clearWiFiCache(void) {
  memset(&_wifiCache, 0, sizeof(_wifiCache));
  ESP.rtcUserMemoryWrite(RTC_WIFI_OFFSET, (uint32_t*) &_wifiCache, sizeof(_wifiCache));
}
