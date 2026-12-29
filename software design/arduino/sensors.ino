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

 void performReadings(void) {
  _readings.ambientCelsiusHundredths = getAmbientCelsiusHundredths();
  _readings.ambientHumidityPercent = getAmbientHumidityPercent();
  _readings.inputCelsiusHundredths = getInputCelsiusHundredths();
  _readings.outputCelsiusHundredths = getOuptuCelsiusHundredths();
  publishReadings();
#if DEBUG
  printReadings();
#endif
 }

int getAmbientCelsiusHundredths(void) {
  if (!_si7021.sensorExists()) return SENSOR_FAULT;
  int celsiusHundredths = _si7021.getCelsiusHundredths();
  if (celsiusHundredths < SI7021_CELSIUS_MIN || celsiusHundredths > SI7021_CELSIUS_MAX) return SENSOR_FAULT;
  return celsiusHundredths;
}

// The datasheet formula gives -6 % to 119 % RH; anything past 0-100 % is clamped to the closest bound
int getAmbientHumidityPercent(void) {
  if (!_si7021.sensorExists()) return SENSOR_FAULT;
  int basisPoints = (int)_si7021.getHumidityBasisPoints();
#if DEBUG
  Serial.print(basisPoints); Serial.println(F(" RH basis points"));
#endif
  basisPoints = constrain(basisPoints, 0, 10000);
  return (basisPoints + 50) / 100;
}

int getInputCelsiusHundredths(void) {
  return getTemperatureCelsiusHundredths(INPUT_THERMISTOR);
}

int getOuptuCelsiusHundredths(void) {
  return getTemperatureCelsiusHundredths(OUTPUT_THERMISTOR);
}

int getTemperatureCelsiusHundredths(int pin) {
  return toHundredths(getTemperatureCelsius(pin));
}

// http://www.ametherm.com/thermistor/ntc-thermistors-steinhart-and-hart-equation
// Returns NAN when the thermistor is faulty or the temperature is implausible
double getTemperatureCelsius(int pin) {
  double thermistance = getThermistance(pin, SERIES_RESISTANCE_OHM);
  if (!isfinite(thermistance) || thermistance <= 0) return NAN;
  double logR = log(thermistance);
  double steinhart = _A[pin];
  steinhart += _B[pin] * logR;
  steinhart += _C[pin] * pow(logR, 3);
  steinhart = 1.0 / steinhart;
  double celsius = kToC(steinhart);
  // A half-open contact can keep the ADC just below the rail fault threshold and give a bogus temperature
  if (!isfinite(celsius) || celsius < THERMISTOR_CELSIUS_MIN || celsius > THERMISTOR_CELSIUS_MAX) {
#if DEBUG
    Serial.print(F("Thermistor fault, implausible temperature = ")); Serial.println(celsius);
#endif
    return NAN;
  }
  return celsius;
}

// Returns NAN when the ADC reading is near a rail (open or shorted thermistor)
double getThermistance(int pin, int rSeriesOhm) {
  enableThermistors();
  double adc = getAverageAnalogRead(pin);
  disableThermistors();
  if (isAdcFault(adc)) {
#if DEBUG
    Serial.print(F("Thermistor fault, ADC = ")); Serial.println(adc);
#endif
    return NAN;
  }
  double thermistance = getResistance(adc, rSeriesOhm);
#if DEBUG
  Serial.print(thermistance); Serial.println(F(" Ohm"));
#endif
  return thermistance;
}

void disableThermistors(void) {
  digitalWrite(THERMISTOR_ENABLE, LOW);
}

void enableThermistors(void) {
  digitalWrite(THERMISTOR_ENABLE, HIGH);
  delay(100);
}

