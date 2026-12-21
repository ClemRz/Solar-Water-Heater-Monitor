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

void printReadings(void) {
  for (int i=0; i<REG_INT_SIZE; i++) {
    Serial.print(F("_readings[")); Serial.print(i); Serial.print(F("] = ")); Serial.println(_readings.intAt[i]);
  }
}

// Longest deep sleep the chip supports, in whole seconds.
long maxSleepSeconds(void) {
  return (long)(ESP.deepSleepMax() / MICROSEC);
}

long clampSleepSeconds(long seconds) {
  return constrain(seconds, 1L, maxSleepSeconds());
}

void deepSleepSeconds(long seconds) {
  seconds = clampSleepSeconds(seconds);
#if DEBUG
  Serial.print(F("Go to sleep for "));
  Serial.print(seconds);
  Serial.println(F("s."));
#endif
  // 64-bit math: seconds * 1e6 overflows a 32-bit long above ~35 min.
  ESP.deepSleep((uint64_t)seconds * (uint64_t)MICROSEC);
}
