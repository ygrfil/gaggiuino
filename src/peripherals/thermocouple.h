/* 09:32 15/03/2023 - change triggering comment */
#ifndef THERMOCOUPLE_H
#define THERMOCOUPLE_H

#include "pindef.h"

#ifdef STARTUP_LOGGER
#include <Adafruit_MAX31855.h>
#else
#include <Adafruit_SPIDevice.h>
#include "temperature_diagnostics.h"
#endif

SPIClass thermoSPI(thermoDI, thermoDO, thermoCLK);
#ifdef STARTUP_LOGGER
Adafruit_MAX31855 thermocouple(thermoCS, &thermoSPI);

static inline float thermocoupleRead(void) {
  return thermocouple.readCelsius();
}
#else
// Use the same bus configuration and four-byte transfer as Adafruit_MAX31855.
// Its readError() starts a second transfer and can report another conversion.
Adafruit_SPIDevice thermocouple(thermoCS, 1000000, SPI_BITORDER_MSBFIRST, SPI_MODE0, &thermoSPI);

static inline uint32_t thermocoupleFrame(void) {
  uint8_t bytes[4]{};
  thermocouple.read(bytes, sizeof(bytes));
  return (uint32_t(bytes[0]) << 24) | (uint32_t(bytes[1]) << 16) | (uint32_t(bytes[2]) << 8) | bytes[3];
}
#endif

static inline void thermocoupleInit(void) {
  thermocouple.begin();
}

#endif
