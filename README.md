# Solar Water Heater Monitor

## Setup

### Credentials

Credentials and deployment IDs are kept out of source control.

- **ESP8266:** copy `software design/esp8266/secrets.h.example` to `software design/esp8266/secrets.h` (gitignored) and fill in `SSID`, `PASSWORD` and `SCRIPT_ID` (the Apps Script web app deployment ID). The sketch doesn't compile without it.
- **Apps Script:** in the script editor, open *Project Settings > Script Properties* and add `SPREADSHEET_ID` with the ID of the target spreadsheet.

### Building

Each sketch has a `sketch.yaml` with an [arduino-cli](https://arduino.github.io/arduino-cli/) build profile that pins the board (FQBN), the core version and the libraries. arduino-cli installs the pinned core on first use, so a clean checkout builds with no other setup:

```sh
arduino-cli compile --profile pro-mini "software design/arduino"
arduino-cli compile --profile generic-1m "software design/esp8266"   # needs secrets.h, see above
```

| Sketch | Board (FQBN) | Core |
|---|---|---|
| `software design/arduino` | Arduino Pro Mini 3.3 V / 8 MHz (`arduino:avr:pro:cpu=8MHzatmega328`) | `arduino:avr` 1.8.6 |
| `software design/esp8266` | Generic ESP8266, 1 MB flash (`esp8266:esp8266:generic:eesz=1M64,FlashMode=dout,baud=115200`) | `esp8266:esp8266` 3.1.2 |

The two third-party libraries are not in the Arduino Library Manager, so they are vendored unmodified under `software design/libraries/`, each with its own license:

- `SI7021`: [mlsorensen/SI7021](https://github.com/mlsorensen/SI7021) at `4d6d81e` (LGPL-2.1).
- `HTTPSRedirect`: [electronicsguy/HTTPSRedirect](https://github.com/electronicsguy/HTTPSRedirect) at `0415a49` (AGPL-3.0).

CI (`.github/workflows/build.yml`) compiles both sketches with these profiles on every push to `master` and every pull request, using the placeholder `secrets.h.example` for the ESP8266.

### I2C readings

Flash the Arduino first when upgrading both boards. Its reply starts with the original eight bytes (four signed 16-bit values, little-endian), followed by a sequence byte and a CRC-8 over the first nine bytes (polynomial `0x07`, initial value `0xFF`, MSB first, no final XOR). The spreadsheet format is unchanged.

The Arduino publishes a frame only after sampling all four values. The ESP8266 checks the frame before and after each ping and uploads only if the sequence changed. It retries a failed exchange with a new ping. The new ESP8266 firmware needs the ten-byte reply.

To test the exchange without hardware, run `c++ -std=c++11 tests/i2c.cpp -o /tmp/i2c-test && /tmp/i2c-test` from the repository root.

### Polling rate

The spreadsheet's `config!B2` cell holds the polling rate in seconds. The ESP8266 accepts only a positive integer, clamped between 10 s and the chip's maximum deep-sleep time (about 3.5 h). Until it receives a valid rate it polls every 5 min. After a failure (I2C, Wi-Fi, HTTPS, or an invalid response) it keeps its last good rate, backing off up to 1 h between retries while failures continue. That state lives in RTC memory, so it survives deep sleep but not a power cycle. Each cycle is also capped at 90 s awake: if anything hangs (for example a request whose connection dies while the Internet comes back), the cycle counts as a failure and the chip goes back to deep sleep, so it resumes on its own once the connection is back.
