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

void initSerial(void) {
  Serial.begin(115200);
  Serial.println();               // Move past the boot ROM output
}

// Turns the radio off right after boot so it draws no current during the I2C phase.
void radioOff(void) {
  WiFi.persistent(false);         // Never write Wi-Fi settings to flash
  WiFi.mode(WIFI_OFF);
  WiFi.forceSleepBegin();
  delay(1);
}

void initI2C(void) {
  Wire.begin();
}

void initSlave(void) {
  pinMode(SLAVE_PING, OUTPUT);
  digitalWrite(SLAVE_PING, HIGH);
}

// Waits for the connection. With failFast, gives up as soon as the access point is
// missing or rejects us (used for the cached access point, which may have changed).
bool waitForWiFi(unsigned long timeoutMs, bool failFast) {
  unsigned long start = millis();
  while (millis() - start < timeoutMs) {
    wl_status_t status = WiFi.status();
    if (status == WL_CONNECTED) return true;
    if (failFast && (status == WL_NO_SSID_AVAIL || status == WL_CONNECT_FAILED)) return false;
    delay(WIFI_POLL_DELAY);
  }
  return WiFi.status() == WL_CONNECTED;
}

// Wakes the radio and connects. Tries the access point cached in RTC memory first
// (no scan), then falls back to a full connect.
bool initWiFi(void) {
#if DEBUG
  Serial.println(F("Start WiFi"));
  unsigned long startMs = millis();
#endif
  WiFi.forceSleepWake();
  delay(1);
  WiFi.mode(WIFI_STA);
#ifdef STATIC_IP
#ifndef STATIC_DNS
#define STATIC_DNS                STATIC_GATEWAY
#endif
  WiFi.config(IPAddress(STATIC_IP), IPAddress(STATIC_GATEWAY), IPAddress(STATIC_SUBNET), IPAddress(STATIC_DNS));
#endif

  bool connected = false;
  uint8_t bssid[WL_MAC_ADDR_LENGTH];
  int32_t channel;
  if (loadWiFiCache(bssid, &channel)) {
    WiFi.begin(SSID, PASSWORD, channel, bssid);
    connected = waitForWiFi(WIFI_FAST_TIMEOUT, true);
#if DEBUG
    Serial.print(F("Fast connect on channel ")); Serial.print(channel);
    Serial.println(connected ? F(" succeeded") : F(" failed, falling back to a full connect"));
#endif
    if (!connected) WiFi.disconnect();
  }
  if (!connected) {
    WiFi.begin(SSID, PASSWORD);
    connected = waitForWiFi(WIFI_TIMEOUT, false);
  }
  if (connected) {
    saveWiFiCache(WiFi.BSSID(), WiFi.channel());
  } else {
    clearWiFiCache();
  }
#if DEBUG
  if (connected) {
    Serial.print(F("Connected to "));
    Serial.print(SSID);
    Serial.print(F(" in ")); Serial.print(millis() - startMs); Serial.println(F("ms"));
    Serial.print(F("IP address: "));
    Serial.println(WiFi.localIP());
  } else {
    Serial.print(F("Failed to connect to "));
    Serial.println(SSID);
  }
#endif
  return connected;
}
