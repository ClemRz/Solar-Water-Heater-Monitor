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

// The ISR serves the last complete frame while the sensors fill _readings.
static ReadingFrame _published;

void publishReadings(void) {
  ReadingFrame next;
  next.readings = _readings;
  next.sequence = _published.sequence + 1;
  next.crc = frameCrc(next);

  noInterrupts();
  _published = next;
  interrupts();
}

void isrOnI2cRequest(void) {
  Wire.write((const uint8_t*) &_published, sizeof(_published));
}
