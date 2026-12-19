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

void onSuccess(long rate) {
  _state.pollingRate = rate;
  _state.failures = 0;
  saveState();
  deepSleepSeconds(rate);
}

void onFailure(void) {
  if (_state.failures < UINT32_MAX) _state.failures++;
  saveState();
#if DEBUG
  Serial.print(F("Cycle failed (")); Serial.print(_state.failures); Serial.println(F(" in a row)."));
#endif
  deepSleepSeconds(failureSleepSeconds(_state.failures, _state.pollingRate));
}
