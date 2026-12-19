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

/*
  Si7021 raw humidity diagnostic (issue #18).

  Talks to the Si7021 with Wire only (no SI7021 library), so every command is sent as a
  single byte. Prints the raw 16-bit RH code, its CRC check and the converted RH, then
  turns the on-chip heater on for HEATER_ON_MS to dry the sensor, turns it off, lets the
  sensor cool down and reads again. Compare the readings with a reference hygrometer.

  Upload to the Pro Mini on its own (the main firmware runs it as an I2C slave) and open
  the serial monitor at 9600 baud.
 */

#include <Wire.h>                 // https://github.com/arduino/Arduino

#define SI7021_ADDRESS            0x40
#define CMD_RH_HOLD               0xE5
#define CMD_TEMP_POST_RH          0xE0
#define CMD_USER1_READ            0xE7
#define CMD_USER1_WRITE           0xE6
#define USER1_HEATER_BIT          2

#define HEATER_ON_MS              30000L
#define COOL_DOWN_MS              30000L

void setup(void) {
  Serial.begin(9600);
  Serial.println();
  Wire.begin();

  Wire.beginTransmission(SI7021_ADDRESS);
  if (Wire.endTransmission() != 0) {
    Serial.println(F("Si7021 not found at 0x40, check wiring"));
    return;
  }

  setHeater(false);
  printUserRegister();

  Serial.println(F("--- Before heating"));
  readAndPrint();

  Serial.println(F("--- Heater on"));
  setHeater(true);
  printUserRegister();
  delay(HEATER_ON_MS);
  Serial.println(F("--- End of heating (heater still on, RH reads low)"));
  readAndPrint();

  setHeater(false);
  printUserRegister();
  Serial.println(F("--- Cooling down"));
  delay(COOL_DOWN_MS);

  Serial.println(F("--- After heating"));
  readAndPrint();
  Serial.println(F("Done, reset to run again"));
}

void loop(void) {
}

void readAndPrint(void) {
  byte data[3];
  if (!command(CMD_RH_HOLD, data, 3)) {
    Serial.println(F("RH read failed"));
    return;
  }
  unsigned int rhCode = (unsigned int)data[0] << 8 | data[1];
  bool crcOk = crc8(data, 2) == data[2];
  double rh = 125.0 * rhCode / 65536.0 - 6.0;

  Serial.print(F("RH code = 0x")); Serial.print(rhCode, HEX);
  Serial.print(F(" (")); Serial.print(rhCode); Serial.print(F(")"));
  Serial.print(F(", status bits = ")); Serial.print(rhCode & 0x03, BIN);
  Serial.print(F(", CRC ")); Serial.println(crcOk ? F("OK") : F("MISMATCH"));
  Serial.print(F("RH = ")); Serial.print(rh); Serial.println(F(" %"));

  if (command(CMD_TEMP_POST_RH, data, 2)) {
    unsigned int tCode = (unsigned int)data[0] << 8 | data[1];
    double celsius = 175.72 * tCode / 65536.0 - 46.85;
    Serial.print(F("T  = ")); Serial.print(celsius); Serial.println(F(" C"));
  }
}

// Sends exactly one command byte, then reads length bytes back
bool command(byte cmd, byte *buf, byte length) {
  Wire.beginTransmission(SI7021_ADDRESS);
  Wire.write(cmd);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((uint8_t)SI7021_ADDRESS, length) != length) return false;
  for (byte i = 0; i < length; i++) buf[i] = Wire.read();
  return true;
}

void setHeater(bool on) {
  byte user1;
  if (!command(CMD_USER1_READ, &user1, 1)) {
    Serial.println(F("User register read failed"));
    return;
  }
  if (on) user1 |= _BV(USER1_HEATER_BIT);
  else user1 &= ~_BV(USER1_HEATER_BIT);
  Wire.beginTransmission(SI7021_ADDRESS);
  Wire.write(CMD_USER1_WRITE);
  Wire.write(user1);
  Wire.endTransmission();
}

void printUserRegister(void) {
  byte user1;
  if (command(CMD_USER1_READ, &user1, 1)) {
    Serial.print(F("User register 1 = 0b")); Serial.print(user1, BIN);
    Serial.print(F(", heater ")); Serial.println(user1 & _BV(USER1_HEATER_BIT) ? F("on") : F("off"));
  }
}

// Si7021 CRC-8: polynomial x^8 + x^5 + x^4 + 1 (0x31), initial value 0x00
byte crc8(const byte *data, byte length) {
  byte crc = 0x00;
  for (byte i = 0; i < length; i++) {
    crc ^= data[i];
    for (byte bit = 0; bit < 8; bit++) crc = crc & 0x80 ? (crc << 1) ^ 0x31 : crc << 1;
  }
  return crc;
}
