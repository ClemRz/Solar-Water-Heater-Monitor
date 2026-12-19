# Solar Water Heater Monitor

## Setup

### Credentials

Credentials and deployment IDs are kept out of source control.

- **ESP8266:** copy `software design/esp8266/secrets.h.example` to `software design/esp8266/secrets.h` (gitignored) and fill in `SSID`, `PASSWORD` and `SCRIPT_ID` (the Apps Script web app deployment ID). The sketch doesn't compile without it.
- **Apps Script:** in the script editor, open *Project Settings > Script Properties* and add `SPREADSHEET_ID` with the ID of the target spreadsheet.

### Polling rate

The spreadsheet's `config!B2` cell holds the polling rate in seconds. The ESP8266 accepts only a positive integer, clamped between 10 s and the chip's maximum deep-sleep time (about 3.5 h). Until it receives a valid rate it polls every 5 min. After a failure (I2C, Wi-Fi, HTTPS, or an invalid response) it keeps its last good rate, backing off up to 1 h between retries while failures continue. That state lives in RTC memory, so it survives deep sleep but not a power cycle.
