#if !defined(STARTUP_LOGGER) || !defined(PRESSURE_DIAGNOSTIC) || !defined(SINGLE_BOARD)
#error Only build this entry point for the isolated Blackpill startup logger
#endif

#include <Arduino.h>
#include "pindef.h"
#include "lcd/lcd_protocol.h"
#include "peripherals/thermocouple.h"
#include "startup_trace.h"

namespace {
using namespace startup_log;
Trace trace;
Replay replay;
lcd::Frame frame;
uint32_t originUs, started, captureStart, lastSample, lastTemp;
uint32_t lastProbe, lastReply, displayAt;
bool gotPage = false, missing = false, displayed = false;
bool capturing = false, done = false, retry = false, watching = false;
int previousSwitches = -1;

uint32_t timestamp() { return micros() - originUs; }

void disableOutput(uint32_t pin) {
  digitalWrite(pin, LOW);
  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
}

void command(const char *text) {
  USART_LCD.print(text);
  for (int i = 0; i < 3; ++i) USART_LCD.write(0xff);
}

void displayMessage(const char *text) {
  if (USART_LCD.availableForWrite() < 64) return;
  USART_LCD.print("popupMSG.t0.txt=\"");
  USART_LCD.print(text);
  command("\"");
  command("page popupMSG");
}

void observeScreen(uint32_t now) {
  // Neither page nor trigger frames are dispatched to the operating firmware.
  for (int i = 0; i < 32 && USART_LCD.available(); ++i) {
    const int byte = USART_LCD.read();
    if (byte < 0) break;
    ++trace.lcdBytes;
    if (!frame.push(static_cast<uint8_t>(byte), now)) continue;
    const auto *b = frame.bytes;
    if (b[0] == 0x88) {
      trace.event(timestamp(), "LCD_BOOT", 1);
      gotPage = false;
    } else if (b[0] == 0x66) {
      trace.event(timestamp(), "LCD_PAGE_ID", b[1]);
      lastReply = now;
      missing = false;
      const auto page = lcd::protocolPage(b[1]);
      if (page != NextionPage::Unknown && !gotPage) {
        gotPage = true;
        displayAt = now;
      }
      if (capturing && !displayed && page == NextionPage::Home) {
        displayMessage("BENCH LOG - NO BREW");
        displayed = true;
        trace.event(timestamp(), "LCD_NOTICE", 1);
      }
    } else if (b[0] == '#') {
      trace.event(timestamp(), b[2] == 'P' ? "LCD_PAGE" : "LCD_TRIGGER", b[3]);
    }
  }
  if (now - lastProbe >= 500 && USART_LCD.availableForWrite() >= 9) {
    command("sendme");
    lastProbe = now;
    trace.event(timestamp(), "LCD_PROBE", 1);
  }
  if (!missing && now - lastReply >= 1500) {
    missing = true;
    trace.event(timestamp(), "LCD_NO_REPLY_MS", now - lastReply);
  }
}

void observeSwitches() {
  const int bits = (digitalRead(brewPin) == LOW) |
    ((digitalRead(steamPin) == LOW) << 1) | ((digitalRead(waterPin) == LOW) << 2);
  if (bits != previousSwitches) {
    previousSwitches = bits;
    trace.event(timestamp(), "SWITCH_BITS", bits);
  }
}

void acquire(Method method) {
  pressureTrace = {};
  const uint32_t at = timestamp();
  float bar = 0.f;
  int16_t counts = 0;
  bool ok;
  if (method == Method::WATCH) ok = readDiagnosticCounts(counts);
  else if (method == Method::READ) ok = getPressure(bar);
  else ok = adsInit(bar);
  const auto duration = timestamp() - at;
  const auto &p = pressureTrace;
  const auto result = classify(ok, pressureFault(), p.haveConversion && p.haveConfig, p.conversion);
  trace.sample({at, duration, p.conversion, p.config, method, result, p.haveConversion, p.haveConfig});
  if (!ok && result != Result::LOW_COUNT && result != Result::HIGH_COUNT) {
    trace.event(timestamp(), "I2C_LINES", (digitalRead(PIN_WIRE_SDA) == HIGH) |
                                         ((digitalRead(PIN_WIRE_SCL) == HIGH) << 1));
  }
  // During WATCH, intact out-of-range words remain observable at normal cadence.
  // Only an actual acquisition error requests another initialization.
  retry = !ok && !(watching && (result == Result::LOW_COUNT || result == Result::HIGH_COUNT));
}

void record(uint32_t now) {
  const uint32_t elapsed = now - captureStart;
  if (elapsed >= CAPTURE_MS) {
    trace.durationUs = timestamp();
    done = true;
    if (gotPage && !missing) displayMessage("USB LOG READY");
    return;
  }
  if (!watching && elapsed >= CHECKED_MS) {
    watching = true;
    trace.event(timestamp(), "WATCH", 1);
    if (retry && trace.sampleCount && trace.samples[trace.sampleCount - 1].hasCount()) retry = false;
  }
  if (now - lastTemp >= 100) {
    lastTemp = now;
    const float temp = thermocoupleRead();
    if (std::isfinite(temp)) trace.event(timestamp(), "TEMP_QUARTER_C", int(temp * 4.f));
    else trace.event(timestamp(), "TEMP_ERROR", thermocouple.readError());
  }
  const uint32_t interval = retry ? pressureRetryDelayMs() : PRESSURE_SAMPLE_MS;
  if (now - lastSample < interval) return;
  const auto method = retry ? Method::RETRY : watching ? Method::WATCH : Method::READ;
  acquire(method);
  lastSample = method == Method::RETRY ? millis() : now;
}

void transmit(uint32_t now) {
  static bool attached = false;
  static uint32_t lastFrame;
  if (!USART_DEBUG.dtr()) {
    attached = false;
    return;
  }
  if (!attached) {
    attached = true;
    replay.reset();
    lastFrame = now - 1700; // 300 ms for the host to finish opening the port.
  }
  if (now - lastFrame < 2000) return;
  if (replay.step(USART_DEBUG, trace)) {
    lastFrame = now;
    replay.reset();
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
  trace.resetFlags = RCC->CSR;
  originUs = micros();
  started = millis();
  lastProbe = started - 400;
  lastReply = started;
  pinMode(brewPin, INPUT_PULLUP);
  pinMode(steamPin, INPUT_PULLUP);
  pinMode(waterPin, INPUT_PULLUP);
  USART_LCD.begin(115200);
  USART_DEBUG.begin(115200);
}

void loop() {
  const uint32_t now = millis();
  if (done) return transmit(now);
  observeScreen(now);
  observeSwitches();
  if (!capturing) {
    // Approximate the regular splash wait and one-second mains frequency
    // measurement without linking any pump, zero-cross or heater code.
    if (now - started < 2100 && (!gotPage || now - displayAt < 1000)) return;
    thermocoupleInit();
    acquire(Method::INIT);
    captureStart = lastSample = millis();
    lastTemp = captureStart - 100;
    capturing = true;
    return;
  }
  record(now);
}
