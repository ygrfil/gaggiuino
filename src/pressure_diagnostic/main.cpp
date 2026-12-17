#ifndef PRESSURE_DIAGNOSTIC
#error The pressure comparison must use its isolated PlatformIO environment
#endif

#include <Arduino.h>
#include <Wire.h>
#include <ADS1X15.h>
#include "pindef.h"
#include "lcd/lcd_protocol.h"
#include "peripherals/pressure_sensor.h"
#include "comparison.h"

namespace {
using namespace pressure_test;
ADS1015 legacy(0x48);
Comparison passes[PASSES];
SignalWindow signalWindow;
unsigned pass = 0;
uint32_t lastSample = 0, started = 0;
lcd::Frame frame;
bool displayReady = false;

bool watchingSignal() {
  return pass == 1 && passes[pass].attempts == PAIRS;
}

void disableOutput(uint32_t pin) {
  digitalWrite(pin, LOW);
  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
}

void command(const char* text) {
  USART_LCD.print(text);
  USART_LCD.write(0xff);
  USART_LCD.write(0xff);
  USART_LCD.write(0xff);
}

void display(uint32_t now) {
  static uint32_t lastProbe = 0, lastPopup = 0;
  static unsigned result = 0;
  for (int i = 0; i < 32 && USART_LCD.available(); ++i) {
    if (!frame.push(USART_LCD.read(), now)) continue;
    if (frame.bytes[0] == 0x88) displayReady = false;
    if (frame.bytes[0] == 0x66 && lcd::protocolPage(frame.bytes[1]) != NextionPage::Unknown)
      displayReady = true;
  }
  if (!displayReady) {
    if (now - lastProbe >= 500) {
      command("sendme");
      lastProbe = now;
    }
    return;
  }
  if (now - lastPopup < 1500) return;
  lastPopup = now;
  char text[POPUP_SIZE];
  if (watchingSignal()) {
    snprintf(text, sizeof(text), "ADC WATCH %u/%u", signalWindow.attempts, WATCH_SAMPLES);
  } else if (pass < PASSES) {
    snprintf(text, sizeof(text), "ADC TEST %u/%u", pass + 1, PASSES);
  } else {
    if (result < WATCH_PAGES) {
      signalWindow.format(text, result);
    } else {
      const unsigned page = result - WATCH_PAGES;
      const unsigned index = page % PASSES;
      passes[index].format(text, index + 1, page >= PASSES);
    }
    result = (result + 1) % (WATCH_PAGES + 2 * PASSES);
  }
  USART_LCD.print("popupMSG.t0.txt=\"");
  USART_LCD.print(text);
  command("\"");
  command("page popupMSG");
}

void beginPass(Comparison& stats) {
  if (pass) Wire.end();
  if (pass == 1) {
    // Use the real startup path. An out-of-range first reading is useful
    // evidence, so keep its diagnostic and continue sampling raw counts.
    float bar;
    if (!adsInit(bar)) snprintf(stats.setup, sizeof(stats.setup), "%s", pressureFault());
  } else {
    // 5fb28ba: explicit Blackpill pins, 100 kHz, prime and discard.
    Wire.begin(PIN_WIRE_SDA, PIN_WIRE_SCL);
    Wire.setClock(100000);
    if (!legacy.begin()) {
      snprintf(stats.setup, sizeof(stats.setup), "OLD INIT ERROR");
      return;
    }
    legacy.setGain(0);
    legacy.setDataRate(4);
    legacy.setMode(0);
    (void)legacy.readADC(0);
  }
}

bool readOld(int16_t& counts) {
  if (digitalRead(PIN_WIRE_SDA) != HIGH || digitalRead(PIN_WIRE_SCL) != HIGH ||
      !legacy.isConnected() || legacy.getError() != 0) return false;
  counts = legacy.getValue();
  return true;
}

void sample(Comparison& stats) {
  int16_t oldCount = 0, newCount = 0;
  bool oldOk, newOk;
  // Adjacent conversions are not simultaneous. Alternate who goes first.
  if (stats.attempts % 2 == 0) {
    oldOk = readOld(oldCount);
    newOk = readDiagnosticCounts(newCount);
  } else {
    newOk = readDiagnosticCounts(newCount);
    oldOk = readOld(oldCount);
  }
  stats.record(oldOk, oldCount, newOk, newCount);
}

void report(uint32_t now) {
  static uint32_t lastReport = 0;
  if (now - lastReport < 3000 || !USART_DEBUG) return;
  lastReport = now;
  USART_DEBUG.println("ADC counts only. Range = min/mean/max. LOW = below calibrated range.");
  char line[200];
  for (unsigned page = 0; page < WATCH_PAGES; ++page) {
    char text[POPUP_SIZE];
    signalWindow.format(text, page);
    USART_DEBUG.print("WATCH ");
    USART_DEBUG.println(text);
  }
  const unsigned samples = signalWindow.attempts - signalWindow.errors;
  if (samples) {
    snprintf(line, sizeof(line), "WATCH mean=%d samples=%u", signalWindow.counts.mean(samples), samples);
    USART_DEBUG.println(line);
  }
  for (unsigned i = 0; i < PASSES; ++i) {
    const auto& s = passes[i];
    snprintf(line, sizeof(line),
      "%u init=%s (%s) pairs=%u/%u errors=%u/%u oldZero=%u",
      i + 1, i == 1 ? "new" : "old", s.setup, s.pairs, s.attempts, s.oldErrors, s.newErrors, s.ambiguousZeros);
    USART_DEBUG.println(line);
    if (!s.pairs) continue;
    snprintf(line, sizeof(line), "OLD %d/%d/%d LOW=%u NEW %d/%d/%d LOW=%u maxDiff=%d",
      s.oldReader.minimum, s.oldReader.mean(s.pairs), s.oldReader.maximum, s.oldReader.low,
      s.newReader.minimum, s.newReader.mean(s.pairs), s.newReader.maximum, s.newReader.low, s.maxDifference);
    USART_DEBUG.println(line);
  }
}
}

void setup() {
  disableOutput(dimmerPin);
  disableOutput(relayPin);
  disableOutput(valvePin);
#ifdef steamValveRelayPin
  disableOutput(steamValveRelayPin);
  disableOutput(steamBoilerRelayPin);
#endif
  USART_LCD.begin(115200);
  USART_DEBUG.begin(115200);
  started = millis();
}

void loop() {
  const uint32_t now = millis();
  display(now);
  if (pass == pressure_test::PASSES) return report(now);
  if (now - started < 1500) return;
  auto& stats = passes[pass];
  if (stats.attempts == 0 && lastSample == 0) {
    beginPass(stats);
    lastSample = millis();
    return;
  }
  if (watchingSignal()) {
    // Keep the converter running after the checked setup and paired reads.
    // Observe all counts at normal cadence, even after an out-of-range value.
    if (now - lastSample < PRESSURE_SAMPLE_MS) return;
    lastSample = now;
    int16_t counts = 0;
    const bool ok = readDiagnosticCounts(counts);
    signalWindow.record(ok, counts);
    if (signalWindow.attempts < WATCH_SAMPLES) return;
  } else {
    // Vary the sampling phase relative to 50 Hz and 60 Hz mains.
    if (now - lastSample < 11) return;
    lastSample = now;
    sample(stats);
    if (stats.attempts < PAIRS || watchingSignal()) return;
  }
  ++pass;
  lastSample = 0;
}
