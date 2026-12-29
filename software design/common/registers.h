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

// Register layout shared by the Arduino (I2C slave) and the ESP8266 (I2C master).
// Both sketches include this file so the layout cannot drift between boards.
// Values are signed: temperatures below 0 °C are negative hundredths (-1000 = -10.00 °C).

#ifndef _REGISTERS_H
#define _REGISTERS_H

#include <stdint.h>

#define REG_INT_SIZE              4
#define REG_BYTE_SIZE             REG_INT_SIZE*2 // Size of the register (consider nuber of bytes)

typedef struct {
  union {
    uint8_t byteAt[REG_BYTE_SIZE];
    int16_t intAt[REG_INT_SIZE];
    struct {
      int16_t ambientCelsiusHundredths;
      int16_t ambientHumidityPercent;
      int16_t inputCelsiusHundredths;
      int16_t outputCelsiusHundredths;
    };
  };
} Readings;

static_assert(sizeof(Readings) == REG_BYTE_SIZE, "Readings must match the I2C register size");

// Keep the four sensor values first, in the same order as the spreadsheet.
struct ReadingFrame {
  Readings readings;
  uint8_t sequence;
  uint8_t crc;
};

static_assert(sizeof(ReadingFrame) == REG_BYTE_SIZE + 2, "Unexpected padding in the I2C frame");

// CRC-8 over the readings and sequence (polynomial 0x07, initial value 0xFF).
// The initial value also makes an all-zero frame invalid before the first reading.
inline uint8_t frameCrc(const ReadingFrame& frame) {
  const uint8_t* bytes = (const uint8_t*) &frame;
  uint8_t crc = 0xFF;
  for (uint8_t i = 0; i < sizeof(frame) - 1; i++) {
    crc ^= bytes[i];
    for (uint8_t bit = 0; bit < 8; bit++) {
      crc = (crc & 0x80) ? (crc << 1) ^ 0x07 : crc << 1;
    }
  }
  return crc;
}

#endif  //_REGISTERS_H
