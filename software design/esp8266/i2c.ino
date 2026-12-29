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

void pingSlave(void) {
  digitalWrite(SLAVE_PING, LOW);
  delay(1*SEC*MILLISEC);
  digitalWrite(SLAVE_PING, HIGH);
}

bool requestFromSlave(ReadingFrame& frame) {
  const int length = sizeof(frame);
  if (Wire.requestFrom(SLAVE_I2C_ADDRESS, length) != length) return false;

  uint8_t* bytes = (uint8_t*) &frame;
  for (int i = 0; i < length; i++) {
    int value = Wire.read();
    if (value < 0) return false;
    bytes[i] = value;
  }
  return frame.crc == frameCrc(frame);
}

bool requestReadings(void) {
  for (int attempt = 1; attempt <= MAX_SLAVE_ATTEMPTS; attempt++) {
    // Compare across this ping, even on the first wake with no RTC history.
    ReadingFrame before, after;
    bool validBefore = requestFromSlave(before);
    pingSlave();
    if (validBefore && requestFromSlave(after) && after.sequence != before.sequence) {
      _readings = after.readings;
#if DEBUG
      printReadings();
#endif
      return true;
    }
#if DEBUG
    Serial.println(F("Slave read failed."));
#endif
    if (attempt < MAX_SLAVE_ATTEMPTS) delay(SLAVE_REINTENT_DELAY*MILLISEC);
  }
  return false;
}
