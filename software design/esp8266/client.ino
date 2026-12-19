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

#ifndef API_TOKEN
#error "Missing API_TOKEN in secrets.h: see secrets.h.example"
#endif

// Accepts only a positive integer number of seconds; clamps it to [MIN_POLLING_RATE, max deep sleep].
bool parsePollingRate(String body, long* rate) {
  body.trim();
  if (body.length() == 0 || body.length() > 9) return false;
  for (unsigned int i = 0; i < body.length(); i++) {
    if (!isDigit(body.charAt(i))) return false;
  }
  long value = body.toInt();
  if (value <= 0) return false;
  *rate = constrain(value, MIN_POLLING_RATE, maxSleepSeconds());
  return true;
}

// Posts the readings. Returns true only on HTTP 200 with a valid polling rate in the body
// (the Apps Script answers "ERR <code>" when it rejects or fails to store the readings).
bool httpsPost(long* rate) {
  std::unique_ptr<HTTPSRedirect> client(new HTTPSRedirect(HTTPS_PORT));
  client->setInsecure();
  // The library always sends a 1-byte body. As form data, Apps Script would parse it into an extra
  // (empty) parameter, which doPost rejects. As text/plain it is ignored.
  client->setContentTypeHeader("text/plain");
  bool connected = false;
  for (int attempt = 1; attempt <= MAX_HTTPS_ATTEMPTS; attempt++) {
    yield();
    if (client->connect(HOST, HTTPS_PORT) == 1) {
      connected = true;
      break;
    }
#if DEBUG
    Serial.println(F("Connection failed."));
#endif
    if (attempt < MAX_HTTPS_ATTEMPTS) delay(HTTPS_REINTENT_DELAY*MILLISEC);
  }

  if (!connected) {
#if DEBUG
    Serial.print(F("Could not connect to server "));
    Serial.println(HOST);
#endif
    return false;
  }

  String url = String(URL) + "?token=" + API_TOKEN + "&valCsv=";
  for (int i = 0; i < REG_INT_SIZE; i ++) url += String(_readings.intAt[i]) + "%2C";
  if (!client->POST(url, HOST, "")) {
#if DEBUG
    Serial.println(F("POST failed."));
#endif
    return false;
  }

  int status = client->getStatusCode();
  String body = client->getResponseBody();
#if DEBUG
  Serial.print(F("HTTP ")); Serial.print(status); Serial.print(F(": ")); Serial.println(body);
#endif
  if (status != 200 || !parsePollingRate(body, rate)) {
#if DEBUG
    Serial.println(F("Rejected response: not HTTP 200 with a positive integer rate."));
#endif
    return false;
  }
  return true;
}
