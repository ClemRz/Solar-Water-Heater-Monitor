// Host test of both sketches' I2C code. No Arduino libraries or boards needed.
#include <assert.h>
#include <string.h>
#include "../software design/common/registers.h"

namespace slave {
  void isrOnI2cRequest();
}

const int LOW = 0, HIGH = 1, SLAVE_PING = 12, SLAVE_I2C_ADDRESS = 9;
const int MAX_SLAVE_ATTEMPTS = 3, SLAVE_REINTENT_DELAY = 1, SEC = 1, MILLISEC = 1000;
bool masked;
void noInterrupts() { masked = true; }
void interrupts() { masked = false; }
void delay(long) {}

struct {
  uint8_t data[sizeof(ReadingFrame)];
  int index;
  int length = sizeof(data);
  int flip = -1;
  int shortAt = sizeof(data);

  void write(const uint8_t* bytes, int size) {
    assert(!masked && size == sizeof(data));
    memcpy(data, bytes, size);
  }

  int requestFrom(int address, int size) {
    assert(address == SLAVE_I2C_ADDRESS && size == sizeof(data));
    slave::isrOnI2cRequest();
    if (flip >= 0) data[flip / 8] ^= 1 << (flip % 8);
    flip = -1;
    index = 0;
    return length;
  }

  int read() { return index < shortAt ? data[index++] : -1; }
} Wire;

namespace slave {
  Readings _readings;
  #include "../software design/arduino/i2c.ino"
}

int pings, missed;
bool corruptReply;
void digitalWrite(int pin, int level) {
  assert(pin == SLAVE_PING);
  if (level == LOW && ++pings > missed) slave::publishReadings();
  if (level == HIGH && corruptReply) Wire.flip = 0;
}

Readings _readings;
#include "../software design/esp8266/i2c.ino"

int main() {
  ReadingFrame frame;
  memcpy(&frame, "123456789", 9);
  assert(frameCrc(frame) == 0xFB);
  assert(!requestFromSlave(frame));  // No reading published yet.

  slave::_readings.ambientCelsiusHundredths = -1000;
  slave::_readings.outputCelsiusHundredths = INT16_MIN;
  slave::publishReadings();
  slave::_readings.ambientCelsiusHundredths = 2150;
  assert(requestFromSlave(frame));
  assert(frame.readings.ambientCelsiusHundredths == -1000);  // Still sampling.

  missed = 2;
  assert(requestReadings() && pings == 3);
  assert(_readings.ambientCelsiusHundredths == 2150);
  assert(_readings.outputCelsiusHundredths == INT16_MIN);

  // Identical values are fresh after a new reading, even at counter wrap.
  for (int i = slave::_published.sequence; i < 255; i++) slave::publishReadings();
  assert(requestReadings() && slave::_published.sequence == 0);

  pings = 0;
  missed = MAX_SLAVE_ATTEMPTS;
  _readings.ambientCelsiusHundredths = 1234;
  assert(!requestReadings() && pings == MAX_SLAVE_ATTEMPTS);
  assert(_readings.ambientCelsiusHundredths == 1234);

  missed = 0;
  Wire.length = sizeof(frame) - 1;
  assert(!requestReadings());
  Wire.length = sizeof(frame);
  Wire.shortAt = 5;
  assert(!requestReadings());  // A byte is missing despite the reported length.
  Wire.shortAt = sizeof(frame);
  for (int bit = 0; bit < 8 * (int) sizeof(frame); bit++) {
    Wire.flip = bit;
    assert(!requestFromSlave(frame));
  }
  corruptReply = true;
  assert(!requestReadings());
  assert(_readings.ambientCelsiusHundredths == 1234);
}
