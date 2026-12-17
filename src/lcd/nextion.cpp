/* 09:32 15/03/2023 - change triggering comment */
#include "lcd.h"
#include "../eeprom_data/settings_validation.h"
#include "pindef.h"
#include "log.h"
#include <Arduino.h>

EasyNex myNex(USART_LCD);
volatile NextionPage lcdCurrentPageId;
volatile NextionPage lcdLastCurrentPageId;
volatile bool lcdUserActivity = false;

namespace {
lcd::Frame frame;
lcd::ManualFlow manual;
bool ready = false;
bool syncRequired = false;
uint32_t lastProbe = 0;
int lastTarget = -1;
int lastTimerState = -1;
int lastBrewSeconds = -1;
uint32_t lastUptime = UINT32_MAX;

// Both preinfusion modes share one soak-time field on the screen.
void uploadSoakTime(const eepromValues_t::profile_t &profile) {
  myNex.writeNum("sk.skTime.val", profile.preinfusionFlowState ? profile.soakTimeFlow : profile.soakTimePressure);
}

void displayRestarted() {
  ready = false;
  syncRequired = false;
  manual = {};
  lastProbe = millis() - 500;
  lastTarget = -1;
  lastTimerState = -1;
  lastBrewSeconds = -1;
  lastUptime = UINT32_MAX;
  lcdCurrentPageId = NextionPage::Unknown;
  lcdLastCurrentPageId = NextionPage::Unknown;
}

void handlePage(uint8_t id) {
  if (id > static_cast<uint8_t>(NextionPage::Led)) return;
  const auto page = static_cast<NextionPage>(id);
  if (page != lcdCurrentPageId) {
    lcdUserActivity = true;
    lcdResetManualFlow();
    lcdCurrentPageId = page;
  }
#ifndef TOF_VL53L0X
  if (page == NextionPage::Home) myNex.writeStr("vis j0,0");
#endif
}

void handleTrigger(uint8_t id) {
  lcdUserActivity = true;
  switch (id) {
    case 1: lcdSaveSettingsTrigger(); break;
    case 2: lcdScalesTareTrigger(); break;
    case 3: lcdHomeScreenScalesTrigger(); break;
    case 4: lcdBrewGraphScalesTareTrigger(); break;
    case 6: lcdRefreshElementsTrigger(); break;
    case 7: lcdQuickProfileSwitch(); break;
    case 8: lcdSaveProfileTrigger(); break;
    case 9: lcdResetSettingsTrigger(); break;
    case 10: lcdLoadDefaultProfileTrigger(); break;
    default: break;
  }
}

bool receiveFrame() {
  const uint32_t now = millis();
  for (int i = 0; i < 32; ++i) {
    const int byte = myNex.readByte();
    if (byte < 0) break;
    if (frame.push(static_cast<uint8_t>(byte), now)) return true;
  }
  return false;
}

// Only used for idle configuration reads. Never dispatch another trigger while
// reading. A page change cancels the transaction. A sendme reply orders any
// outstanding numeric replies before the next get, including after a timeout.
bool waitFor(uint8_t type) {
  const uint32_t start = millis();
  while (millis() - start < 75) {
    if (!receiveFrame()) continue;
    if (frame.bytes[0] == type) return true;
    if (frame.bytes[0] == 0x88) {
      displayRestarted();
      return false;
    }
    if (frame.bytes[0] == '#' && frame.bytes[2] == 'P') {
      const auto previousPage = lcdCurrentPageId;
      handlePage(frame.bytes[3]);
      if (lcdCurrentPageId != previousPage) return false;
    }
  }
  return false;
}

bool getValue(const String &component, uint8_t type) {
  if (!ready) return false;
  if (syncRequired || manual.waiting()) {
    myNex.writeStr("sendme");
    if (!waitFor(0x66)) return false;
    manual = {};
  }
  myNex.writeStr("get " + component);
  syncRequired = !waitFor(type);
  return !syncRequired;
}

struct SettingsReader {
  bool ok = true;

  uint32_t number(const char *key, uint32_t limit = UINT16_MAX) {
    if (!ok) return 0;
    ok = getValue(key, 0x71) && lcd::numberValid(frame.number(), limit);
    return ok ? frame.number() : 0;
  }

  bool commit(eepromValues_t &settings, const eepromValues_t &candidate) const {
    if (!ok || !eepromValuesValid(candidate)) return false;
    settings = candidate;
    return true;
  }
};
}

// decode/encode bit packing.
// format is 000000sd rrrrrrrr gggggggg bbbbbbbb, where s = state, d = disco, r/g/b = colors
void lcdDecodeLedSettings(uint32_t code, bool &state, bool &disco, uint8_t &r, uint8_t &g, uint8_t &b) {
  state = (code & 0x02000000);
  disco = (code & 0x01000000);
  r     = (code & 0x00FF0000) >> 16;
  g     = (code & 0x0000FF00) >> 8;
  b     = (code & 0x000000FF);
}

uint32_t lcdEncodeLedSettings(bool state, bool disco, uint8_t r, uint8_t g, uint8_t b) {
  uint32_t code;
  code = state ? 0x01 : 0x00;
  code = (code << 1) | (disco ? 0x01 : 0x00);
  code = (code << 8) | (r & 0xFF);
  code = (code << 8) | (g & 0xFF);
  code = (code << 8) | (b & 0xFF);
  return code;
}

void lcdInit(void) {
  myNex.begin(115200);
  const uint32_t start = millis();
  displayRestarted();
  while (!ready && millis() - start < 1000) lcdListen();
}

bool lcdReady(void) {
  return ready;
}

void lcdListen(void) {
  const uint32_t now = millis();
  if ((!ready || syncRequired) && now - lastProbe >= 500) {
    myNex.writeStr("sendme"); // MCU-only resets can miss the LCD startup notification.
    lastProbe = now;
  }
  if (ready) lcdShowPopup(nullptr);
  if (!receiveFrame()) return;
  switch (frame.bytes[0]) {
    case 0x88:
      displayRestarted();
      break;
    case 0x66:
      syncRequired = false;
      if (!ready) {
        const auto page = lcd::protocolPage(frame.bytes[1]);
        if (page == NextionPage::Unknown) {
          if (frame.bytes[1] == 0) myNex.writeStr("splash.build_version.txt", AUTO_VERSION);
          break;
        }
        // On MCU-only resets the display may still be on a maintenance page.
        // No previous page was edited in this session, so only fetch the mode.
        lcdLastCurrentPageId = NextionPage::Unknown;
        handlePage(static_cast<uint8_t>(page));
        ready = true;
        // A powered display can retain the interrupted shot or steam flags.
        // Clear them before Home derives its mode and loads the brew graph.
        lcdBrewTimerStop();
        lcdTargetState(0);
      }
      break;
    case '#':
      if (frame.bytes[2] == 'P') handlePage(frame.bytes[3]);
      else if (ready) handleTrigger(frame.bytes[3]);
      break;
    case 0x71:
      if (manual.waiting()) manual.accept(frame.number(), millis());
      break;
    default: break;
  }
}

void lcdWakeUp(void) {
  myNex.writeNum("sleep", 0);
}

bool lcdConsumeUserActivity(void) {
  const bool hadActivity = lcdUserActivity;
  lcdUserActivity = false;
  return hadActivity;
}

// The Home timer only paints the selected button. Mirror the original HMI's
// tap colors without simulating a click (which would send another trigger).
void lcdHighlightProfile(uint8_t index) {
  for (uint8_t i = 0; i < MAX_PROFILES; ++i) {
    const String button = String("qPf") + (i + 1);
    if (i == index) {
      myNex.writeStr(button + ".bco=" + button + ".bco2");
      myNex.writeStr(button + ".pco=" + button + ".pco2");
    } else {
      myNex.writeStr(button + ".bco=16938");
      myNex.writeStr(button + ".pco=65535");
    }
  }
}

void lcdUploadProfile(eepromValues_t &eepromCurrentValues) {
  // Highlight the active profile
  myNex.writeNum("pId", eepromCurrentValues.activeProfile + 1  /* 1-offset in nextion */);
  String buttonElemId = String("home.qPf") + (eepromCurrentValues.activeProfile + 1) + ".txt";
  myNex.writeStr(buttonElemId, ACTIVE_PROFILE(eepromCurrentValues).name);

  // Temp
  myNex.writeNum("sT.setPoint.val", ACTIVE_PROFILE(eepromCurrentValues).setpoint);
  // PI
  myNex.writeNum("piState", ACTIVE_PROFILE(eepromCurrentValues).preinfusionState);
  myNex.writeNum("piFlowState", ACTIVE_PROFILE(eepromCurrentValues).preinfusionFlowState);

  if(ACTIVE_PROFILE(eepromCurrentValues).preinfusionFlowState == 0) {
    myNex.writeNum("pi.piTime.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionSec);
    myNex.writeNum("pi.piFlow.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionPressureFlowTarget * 10.f);
    myNex.writeNum("pi.piBar.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionBar * 10.f);
  }
  else {
    myNex.writeNum("pi.piTime.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionFlowTime);
    myNex.writeNum("pi.piFlow.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionFlowVol * 10.f);
    myNex.writeNum("pi.piBar.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionFlowPressureTarget * 10.f);
  }
  myNex.writeNum("pi.piPumped.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionFilled);
  myNex.writeNum("piRPressure", ACTIVE_PROFILE(eepromCurrentValues).preinfusionPressureAbove);
  myNex.writeNum("pi.piAbove.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionWeightAbove * 10.f);

  // SOAK
  myNex.writeNum("skState", ACTIVE_PROFILE(eepromCurrentValues).soakState);

  uploadSoakTime(ACTIVE_PROFILE(eepromCurrentValues));

  myNex.writeNum("sk.skBar.val", ACTIVE_PROFILE(eepromCurrentValues).soakKeepPressure * 10.f);
  myNex.writeNum("sk.skFlow.val", ACTIVE_PROFILE(eepromCurrentValues).soakKeepFlow * 10.f);
  myNex.writeNum("sk.skBelow.val", ACTIVE_PROFILE(eepromCurrentValues).soakBelowPressure * 10.f);
  myNex.writeNum("sk.skAbv.val", ACTIVE_PROFILE(eepromCurrentValues).soakAbovePressure * 10.f);
  myNex.writeNum("sk.skWAbv.val", ACTIVE_PROFILE(eepromCurrentValues).soakAboveWeight * 10.f);
  // PI -> PF
  myNex.writeNum("sk.skRamp.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionRamp);
  myNex.writeNum("skCrv", ACTIVE_PROFILE(eepromCurrentValues).preinfusionRampSlope);
  // PROFILING
  // Adnvanced transition profile
  myNex.writeNum("paState", ACTIVE_PROFILE(eepromCurrentValues).tpState);
  myNex.writeNum("paType", ACTIVE_PROFILE(eepromCurrentValues).tpType);
  if(ACTIVE_PROFILE(eepromCurrentValues).tpType == 0) {
    myNex.writeNum("tp.tStart.val", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingStart * 10.f);
    myNex.writeNum("tp.tEnd.val", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingFinish * 10.f);
    myNex.writeNum("tp.tHold.val", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingHold);
    myNex.writeNum("tp.hLim.val", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingHoldLimit * 10.f);
    myNex.writeNum("tp.tSlope.val", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingSlope);
    myNex.writeNum("paCrv", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingSlopeShape);
    myNex.writeNum("tp.tLim.val", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingFlowRestriction * 10.f);
  } else {
    myNex.writeNum("tp.tStart.val", ACTIVE_PROFILE(eepromCurrentValues).tfProfileStart * 10.f);
    myNex.writeNum("tp.tEnd.val", ACTIVE_PROFILE(eepromCurrentValues).tfProfileEnd * 10.f);
    myNex.writeNum("tp.tHold.val", ACTIVE_PROFILE(eepromCurrentValues).tfProfileHold);
    myNex.writeNum("tp.hLim.val", ACTIVE_PROFILE(eepromCurrentValues).tfProfileHoldLimit * 10.f);
    myNex.writeNum("tp.tSlope.val", ACTIVE_PROFILE(eepromCurrentValues).tfProfileSlope);
    myNex.writeNum("paCrv", ACTIVE_PROFILE(eepromCurrentValues).tfProfileSlopeShape);
    myNex.writeNum("tp.tLim.val", ACTIVE_PROFILE(eepromCurrentValues).tfProfilingPressureRestriction * 10.f);
  }
  // Main profile
  myNex.writeNum("ppState", ACTIVE_PROFILE(eepromCurrentValues).profilingState);
  myNex.writeNum("ppType", ACTIVE_PROFILE(eepromCurrentValues).mfProfileState);
  if(ACTIVE_PROFILE(eepromCurrentValues).mfProfileState == 0) {
    myNex.writeNum("pf.pStart.val", ACTIVE_PROFILE(eepromCurrentValues).mpProfilingStart * 10.f);
    myNex.writeNum("pf.pEnd.val", ACTIVE_PROFILE(eepromCurrentValues).mpProfilingFinish * 10.f);
    myNex.writeNum("pf.pSlope.val", ACTIVE_PROFILE(eepromCurrentValues).mpProfilingSlope);
    myNex.writeNum("pfCrv", ACTIVE_PROFILE(eepromCurrentValues).mpProfilingSlopeShape);
    myNex.writeNum("pf.pLim.val", ACTIVE_PROFILE(eepromCurrentValues).mpProfilingFlowRestriction * 10.f);
  } else {
    myNex.writeNum("pf.pStart.val", ACTIVE_PROFILE(eepromCurrentValues).mfProfileStart * 10.f);
    myNex.writeNum("pf.pEnd.val", ACTIVE_PROFILE(eepromCurrentValues).mfProfileEnd * 10.f);
    myNex.writeNum("pf.pSlope.val", ACTIVE_PROFILE(eepromCurrentValues).mfProfileSlope);
    myNex.writeNum("pfCrv", ACTIVE_PROFILE(eepromCurrentValues).mfProfileSlopeShape);
    myNex.writeNum("pf.pLim.val", ACTIVE_PROFILE(eepromCurrentValues).mfProfilingPressureRestriction * 10.f);
  }
  // Dose settings
  myNex.writeNum("shotState", ACTIVE_PROFILE(eepromCurrentValues).stopOnWeightState);
  myNex.writeNum("dS.numDose.val", ACTIVE_PROFILE(eepromCurrentValues).shotDose * 10.f);
  myNex.writeNum("shotPreset", ACTIVE_PROFILE(eepromCurrentValues).shotPreset);
  myNex.writeNum("dS.numDoseForced.val", ACTIVE_PROFILE(eepromCurrentValues).shotStopOnCustomWeight * 10.f);
}

void lcdUploadCfg(eepromValues_t &eepromCurrentValues) {
  // Profile names for all buttons
  myNex.writeStr("home.qPf1.txt", eepromCurrentValues.profiles[0].name);
  myNex.writeStr("home.qPf2.txt", eepromCurrentValues.profiles[1].name);
  myNex.writeStr("home.qPf3.txt", eepromCurrentValues.profiles[2].name);
  myNex.writeStr("home.qPf4.txt", eepromCurrentValues.profiles[3].name);
  myNex.writeStr("home.qPf5.txt", eepromCurrentValues.profiles[4].name);

  // More brew settings
  myNex.writeNum("bckHome", eepromCurrentValues.homeOnShotFinish);
  myNex.writeNum("basketPrefill", eepromCurrentValues.basketPrefill);
  myNex.writeNum("deltaState", eepromCurrentValues.brewDeltaState);

  // System settings
  myNex.writeNum("sT.steamSetPoint.val", eepromCurrentValues.steamSetPoint);
  myNex.writeNum("sT.offSet.val", eepromCurrentValues.offsetTemp);
  myNex.writeNum("sT.hpwr.val", eepromCurrentValues.hpwr);
  myNex.writeNum("sT.mDiv.val", eepromCurrentValues.mainDivider);
  myNex.writeNum("sT.bDiv.val", eepromCurrentValues.brewDivider);

  myNex.writeNum("sP.n1.val", eepromCurrentValues.lcdSleep);
  myNex.writeNum("sP.lc1.val", eepromCurrentValues.scalesF1);
  myNex.writeNum("sP.lc2.val", eepromCurrentValues.scalesF2);
  myNex.writeNum("sP.pump_zero.val", lcd::pumpCalibrationUnits(eepromCurrentValues.pumpFlowAtZero));
  myNex.writeNum("warmupState", eepromCurrentValues.warmupState);

  // Led
  myNex.writeNum("ledNum",
    lcdEncodeLedSettings(
      eepromCurrentValues.ledState,
      eepromCurrentValues.ledDisco,
      eepromCurrentValues.ledR,
      eepromCurrentValues.ledG,
      eepromCurrentValues.ledB
    )
  );

  lcdUploadProfile(eepromCurrentValues);
  // Home computes the dose label and profile selection in its load event.
  if (lcdCurrentPageId == NextionPage::Home) myNex.writeStr("page home");
}

void uploadPageCfg(eepromValues_t &eepromCurrentValues, SystemState &sys) {
  // Updating only page specific elements as necessary to speed up things and avoid needless writes.
  switch (lcdCurrentPageId) {
    case NextionPage::BrewPreinfusion:
      // PI
      myNex.writeNum("piState", ACTIVE_PROFILE(eepromCurrentValues).preinfusionState);
      myNex.writeNum("piFlowState", ACTIVE_PROFILE(eepromCurrentValues).preinfusionFlowState);

      if(ACTIVE_PROFILE(eepromCurrentValues).preinfusionFlowState == 0) {
        myNex.writeNum("pi.piTime.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionSec);
        myNex.writeNum("pi.piFlow.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionPressureFlowTarget * 10.f);
        myNex.writeNum("pi.piBar.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionBar * 10.f);
      }
      else {
        myNex.writeNum("pi.piTime.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionFlowTime);
        myNex.writeNum("pi.piFlow.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionFlowVol * 10.f);
        myNex.writeNum("pi.piBar.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionFlowPressureTarget * 10.f);
      }
      myNex.writeNum("pi.piPumped.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionFilled);
      myNex.writeNum("piRPressure", ACTIVE_PROFILE(eepromCurrentValues).preinfusionPressureAbove);
      myNex.writeNum("pi.piAbove.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionWeightAbove * 10.f);
      uploadSoakTime(ACTIVE_PROFILE(eepromCurrentValues));
      break;
    case NextionPage::BrewSoak:
      myNex.writeNum("skState", ACTIVE_PROFILE(eepromCurrentValues).soakState);

      uploadSoakTime(ACTIVE_PROFILE(eepromCurrentValues));

      myNex.writeNum("sk.skBar.val", ACTIVE_PROFILE(eepromCurrentValues).soakKeepPressure * 10.f);
      myNex.writeNum("sk.skFlow.val", ACTIVE_PROFILE(eepromCurrentValues).soakKeepFlow * 10.f);
      myNex.writeNum("sk.skBelow.val", ACTIVE_PROFILE(eepromCurrentValues).soakBelowPressure * 10.f);
      myNex.writeNum("sk.skAbv.val", ACTIVE_PROFILE(eepromCurrentValues).soakAbovePressure * 10.f);
      myNex.writeNum("sk.skWAbv.val", ACTIVE_PROFILE(eepromCurrentValues).soakAboveWeight * 10.f);
      // PI -> PF
      myNex.writeNum("sk.skRamp.val", ACTIVE_PROFILE(eepromCurrentValues).preinfusionRamp);
      myNex.writeNum("skCrv", ACTIVE_PROFILE(eepromCurrentValues).preinfusionRampSlope);
      break;
    case NextionPage::BrewProfiling:
      // PROFILING
      myNex.writeNum("ppState", ACTIVE_PROFILE(eepromCurrentValues).profilingState);
      myNex.writeNum("ppType", ACTIVE_PROFILE(eepromCurrentValues).mfProfileState);

      if(ACTIVE_PROFILE(eepromCurrentValues).mfProfileState == 0) {
        myNex.writeNum("pf.pStart.val", ACTIVE_PROFILE(eepromCurrentValues).mpProfilingStart * 10.f);
        myNex.writeNum("pf.pEnd.val", ACTIVE_PROFILE(eepromCurrentValues).mpProfilingFinish * 10.f);
        myNex.writeNum("pf.pSlope.val", ACTIVE_PROFILE(eepromCurrentValues).mpProfilingSlope);
        myNex.writeNum("pfCrv", ACTIVE_PROFILE(eepromCurrentValues).mpProfilingSlopeShape);
        myNex.writeNum("pf.pLim.val", ACTIVE_PROFILE(eepromCurrentValues).mpProfilingFlowRestriction * 10.f);
      } else {
        myNex.writeNum("pf.pStart.val", ACTIVE_PROFILE(eepromCurrentValues).mfProfileStart * 10.f);
        myNex.writeNum("pf.pEnd.val", ACTIVE_PROFILE(eepromCurrentValues).mfProfileEnd * 10.f);
        myNex.writeNum("pf.pSlope.val", ACTIVE_PROFILE(eepromCurrentValues).mfProfileSlope);
        myNex.writeNum("pfCrv", ACTIVE_PROFILE(eepromCurrentValues).mfProfileSlopeShape);
        myNex.writeNum("pf.pLim.val", ACTIVE_PROFILE(eepromCurrentValues).mfProfilingPressureRestriction * 10.f);
      }
      break;
    case NextionPage::BrewTransitionProfile:
      myNex.writeNum("paState", ACTIVE_PROFILE(eepromCurrentValues).tpState);
      myNex.writeNum("paType", ACTIVE_PROFILE(eepromCurrentValues).tpType);
      // Adnvanced transition profile
      if(ACTIVE_PROFILE(eepromCurrentValues).tpType == 0) {
        myNex.writeNum("tp.tStart.val", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingStart * 10.f);
        myNex.writeNum("tp.tEnd.val", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingFinish * 10.f);
        myNex.writeNum("tp.tHold.val", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingHold);
        myNex.writeNum("tp.hLim.val", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingHoldLimit * 10.f);
        myNex.writeNum("tp.tSlope.val", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingSlope);
        myNex.writeNum("paCrv", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingSlopeShape);
        myNex.writeNum("tp.tLim.val", ACTIVE_PROFILE(eepromCurrentValues).tpProfilingFlowRestriction * 10.f);
      } else {
        myNex.writeNum("tp.tStart.val", ACTIVE_PROFILE(eepromCurrentValues).tfProfileStart * 10.f);
        myNex.writeNum("tp.tEnd.val", ACTIVE_PROFILE(eepromCurrentValues).tfProfileEnd * 10.f);
        myNex.writeNum("tp.tHold.val", ACTIVE_PROFILE(eepromCurrentValues).tfProfileHold);
        myNex.writeNum("tp.hLim.val", ACTIVE_PROFILE(eepromCurrentValues).tfProfileHoldLimit * 10.f);
        myNex.writeNum("tp.tSlope.val", ACTIVE_PROFILE(eepromCurrentValues).tfProfileSlope);
        myNex.writeNum("paCrv", ACTIVE_PROFILE(eepromCurrentValues).tfProfileSlopeShape);
        myNex.writeNum("tp.tLim.val", ACTIVE_PROFILE(eepromCurrentValues).tfProfilingPressureRestriction * 10.f);
      }
      break;
    default:
      lcdUploadCfg(eepromCurrentValues);
      break;
  }
}

namespace {
void lcdFetchPreinfusion(SettingsReader &read, eepromValues_t::profile_t &profile, bool keepMode = false) {
  profile.preinfusionState = read.number("piState", 1);
  if (!keepMode) profile.preinfusionFlowState = read.number("piFlowState", 1);

  if(profile.preinfusionFlowState == 0) {
    profile.preinfusionSec = read.number("pi.piTime.val");
    profile.preinfusionPressureFlowTarget = read.number("pi.piFlow.val") / 10.f;
    profile.preinfusionBar = read.number("pi.piBar.val") / 10.f;
  }
  else {
    profile.preinfusionFlowTime = read.number("pi.piTime.val");
    profile.preinfusionFlowVol = read.number("pi.piFlow.val") / 10.f;
    profile.preinfusionFlowPressureTarget = read.number("pi.piBar.val") / 10.f;
  }
  profile.preinfusionFilled = read.number("pi.piPumped.val");
  profile.preinfusionPressureAbove = read.number("piRPressure", 1);
  profile.preinfusionWeightAbove = read.number("pi.piAbove.val") / 10.f;
}

void lcdFetchSoak(SettingsReader &read, eepromValues_t::profile_t &profile) {
  // SOAK
  profile.soakState = read.number("skState", 1);

  if(profile.preinfusionFlowState == 0)
    profile.soakTimePressure = read.number("sk.skTime.val");
  else
    profile.soakTimeFlow = read.number("sk.skTime.val");

  profile.soakKeepPressure = read.number("sk.skBar.val") / 10.f;
  profile.soakKeepFlow = read.number("sk.skFlow.val") / 10.f;
  profile.soakBelowPressure = read.number("sk.skBelow.val") / 10.f;
  profile.soakAbovePressure = read.number("sk.skAbv.val") / 10.f;
  profile.soakAboveWeight = read.number("sk.skWAbv.val") / 10.f;
  // PI -> PF
  profile.preinfusionRamp = read.number("sk.skRamp.val");
  profile.preinfusionRampSlope = read.number("skCrv");
}

void lcdFetchBrewProfile(SettingsReader &read, eepromValues_t::profile_t &profile, bool keepMode = false) {
  // PROFILING
  profile.profilingState = read.number("ppState", 1);
  if (!keepMode) profile.mfProfileState = read.number("ppType", 1);

  if(profile.mfProfileState == 0) {
    profile.mpProfilingStart = read.number("pf.pStart.val") / 10.f;
    profile.mpProfilingFinish = read.number("pf.pEnd.val") / 10.f;
    profile.mpProfilingSlope = read.number("pf.pSlope.val");
    profile.mpProfilingSlopeShape = read.number("pfCrv");
    profile.mpProfilingFlowRestriction = read.number("pf.pLim.val") / 10.f;
  } else {
    profile.mfProfileStart = read.number("pf.pStart.val") / 10.f;
    profile.mfProfileEnd = read.number("pf.pEnd.val") / 10.f;
    profile.mfProfileSlope = read.number("pf.pSlope.val");
    profile.mfProfileSlopeShape = read.number("pfCrv");
    profile.mfProfilingPressureRestriction = read.number("pf.pLim.val") / 10.f;
  }
}

void lcdFetchTransitionProfile(SettingsReader &read, eepromValues_t::profile_t &profile, bool keepMode = false) {
  profile.tpState = read.number("paState", 1);
  if (!keepMode) profile.tpType = read.number("paType", 1);

  if(profile.tpType == 0) {
    profile.tpProfilingStart = read.number("tp.tStart.val") / 10.f;
    profile.tpProfilingFinish = read.number("tp.tEnd.val") / 10.f;
    profile.tpProfilingHold = read.number("tp.tHold.val");
    profile.tpProfilingHoldLimit = read.number("tp.hLim.val") / 10.f;
    profile.tpProfilingSlope = read.number("tp.tSlope.val");
    profile.tpProfilingSlopeShape = read.number("paCrv");
    profile.tpProfilingFlowRestriction = read.number("tp.tLim.val") / 10.f;
  } else {
    profile.tfProfileStart = read.number("tp.tStart.val") / 10.f;
    profile.tfProfileEnd = read.number("tp.tEnd.val") / 10.f;
    profile.tfProfileHold = read.number("tp.tHold.val");
    profile.tfProfileHoldLimit = read.number("tp.hLim.val") / 10.f;
    profile.tfProfileSlope = read.number("tp.tSlope.val");
    profile.tfProfileSlopeShape = read.number("paCrv");
    profile.tfProfilingPressureRestriction = read.number("tp.tLim.val") / 10.f;
  }
}

void lcdFetchDoseSettings(SettingsReader &read, eepromValues_t::profile_t &profile) {
  profile.stopOnWeightState = read.number("shotState", 1);
  profile.shotDose = read.number("dS.numDose.val") / 10.f;
  profile.shotStopOnCustomWeight = read.number("dS.numDoseForced.val") / 10.f;
  profile.shotPreset = read.number("shotPreset");
}

void lcdFetchTemp(SettingsReader &read, eepromValues_t::profile_t &profile) {
  profile.setpoint = read.number("sT.setPoint.val");
}

void lcdFetchBrewSettings(SettingsReader &read, eepromValues_t &settings) {
  // More brew settings
  settings.homeOnShotFinish = read.number("bckHome", 1);
  settings.basketPrefill = read.number("basketPrefill", 1);
  settings.brewDeltaState = read.number("deltaState", 1);
}

void lcdFetchBoiler(SettingsReader &read, eepromValues_t &settings) {
  settings.steamSetPoint = read.number("sT.steamSetPoint.val");
  settings.offsetTemp = read.number("sT.offSet.val");
  settings.hpwr = read.number("sT.hpwr.val");
  settings.mainDivider = read.number("sT.mDiv.val");
  settings.brewDivider = read.number("sT.bDiv.val");
}

void lcdFetchSystem(SettingsReader &read, eepromValues_t &settings) {
  // System settings
  settings.lcdSleep = read.number("sP.n1.val"); // nextion sleep var
  settings.warmupState = read.number("warmupState", 1);
  settings.scalesF1 = static_cast<int32_t>(read.number("sP.lc1.val", UINT32_MAX));
  settings.scalesF2 = static_cast<int32_t>(read.number("sP.lc2.val", UINT32_MAX));
  settings.pumpFlowAtZero = read.number("sP.pump_zero.val") / 10000.f;
}

}

bool lcdFetchCurrentProfile(eepromValues_t &settings) {
  // A long press can target a different profile from the one running.
  auto candidate = settings;
  if (!lcdGetSelectedProfile(candidate.activeProfile)) return false;
  auto &profile = ACTIVE_PROFILE(candidate);
  const String key = String("home.qPf") + (candidate.activeProfile + 1) + ".txt";
  if (!getValue(key, 0x70)) return false;
  // The text frame reserves exactly PROFILE_NAME_LENGTH bytes including its terminator.
  std::memcpy(profile.name, frame.bytes + 1, sizeof(profile.name));
  SettingsReader read;
  lcdFetchPreinfusion(read, profile);
  lcdFetchSoak(read, profile);
  lcdFetchBrewProfile(read, profile);
  lcdFetchTransitionProfile(read, profile);
  lcdFetchDoseSettings(read, profile);
  lcdFetchTemp(read, profile);
  return read.commit(settings, candidate);
}

bool lcdFetchLed(eepromValues_t &settings) {
  SettingsReader read;
  const uint32_t code = read.number("ledNum", 0x03ffffffu);
  if (!read.ok) return false;
  lcdDecodeLedSettings(code, settings.ledState, settings.ledDisco, settings.ledR, settings.ledG, settings.ledB);
  return true;
}

bool lcdFetchPage(eepromValues_t &settings, NextionPage page, int targetProfile) {
  if (targetProfile < 0 || targetProfile >= MAX_PROFILES) return false;
  SettingsReader read;
  auto candidate = settings;
  switch (page) {
    case NextionPage::BrewMore:
      lcdFetchBrewSettings(read, candidate);
      break;
    case NextionPage::BrewPreinfusion:
      lcdFetchPreinfusion(read, candidate.profiles[targetProfile]);
      break;
    case NextionPage::BrewSoak:
      lcdFetchSoak(read, candidate.profiles[targetProfile]);
      break;
    case NextionPage::BrewProfiling:
      lcdFetchBrewProfile(read, candidate.profiles[targetProfile]);
      break;
    case NextionPage::BrewTransitionProfile:
      lcdFetchTransitionProfile(read, candidate.profiles[targetProfile]);
      break;
    case NextionPage::SettingsBoiler:
      lcdFetchTemp(read, candidate.profiles[targetProfile]);
      lcdFetchBoiler(read, candidate);
      break;
    case NextionPage::SettingsSystem:
      lcdFetchSystem(read, candidate);
      break;
    case NextionPage::ShotSettings:
      lcdFetchDoseSettings(read, candidate.profiles[targetProfile]);
      break;
    case NextionPage::Led:
      return lcdFetchLed(settings);
    default:
      return true;
  }
  return read.commit(settings, candidate);
}

bool lcdGetSelectedProfile(uint8_t &profile) {
  SettingsReader read;
  const uint32_t id = read.number("pId", MAX_PROFILES);
  if (!read.ok || id == 0) return false;
  profile = static_cast<uint8_t>(id - 1);
  return true;
}

bool lcdSwitchMode(eepromValues_t &settings) {
  // Trigger 6 changes the selector, but the numeric fields still represent
  // the outgoing mode. Capture them before uploading the incoming values.
  auto candidate = settings;
  auto& profile = ACTIVE_PROFILE(candidate);
  SettingsReader read;
  switch (lcdCurrentPageId) {
    case NextionPage::BrewPreinfusion:
      lcdFetchPreinfusion(read, profile, true);
      profile.preinfusionFlowState = read.number("piFlowState", 1);
      break;
    case NextionPage::BrewProfiling:
      lcdFetchBrewProfile(read, profile, true);
      profile.mfProfileState = read.number("ppType", 1);
      break;
    case NextionPage::BrewTransitionProfile:
      lcdFetchTransitionProfile(read, profile, true);
      profile.tpType = read.number("paType", 1);
      break;
    default:
      return false;
  }
  return read.commit(settings, candidate);
}

bool lcdGetManualFlowVol(int &tenths) {
  if (!ready || lcdCurrentPageId != NextionPage::BrewManual) return false;
  const uint32_t now = millis();
  if (manual.expired(now)) lcdResetManualFlow();
  if (syncRequired) return false;
  if (manual.requestDue(now)) myNex.writeStr("get h0.val");
  return manual.sample(tenths, now);
}

void lcdResetManualFlow() {
  // Drain a pending response before a new shot can request a slider value.
  if (manual.waiting()) {
    syncRequired = true;
    lastProbe = millis() - 500;
  }
  manual = {};
}

int lcdGetSelectedOperationalMode(void) {
  SettingsReader read;
  const auto mode = read.number("modeSelect", 12);
  return read.ok ? static_cast<int>(mode) : -1;
}

void lcdSetDescaleCycle(int cycle) {
  myNex.writeNum("j0.val", cycle);
}

void lcdSetPressure(float val) {
  myNex.writeNum("pressure.val", val > 0.f && val < 1000.f ? val : 0.f);
}

void lcdSetUpTime(uint32_t seconds) {
  if (!ready || seconds == lastUptime) return;
  myNex.writeNum("systemUpTime", seconds);
  lastUptime = seconds;
}

void lcdSetTemperature(uint16_t val) {
  myNex.writeNum("currentTemp", val);
}

void lcdSetTemperatureDecimal(uint16_t val) {
  myNex.writeNum("dE.val", val);
}

void lcdSetWeight(float val) {
  char text[16];
  if (lcd::formatWeight(text, val)) myNex.writeStr("weight.txt", text);
}

void lcdSetFlow(int val) {
  myNex.writeNum("flow.val", val > 0 ? val : 0);
}

void lcdShowDebug(int val1, int val2) {
  myNex.writeNum("debug1",val1);
  myNex.writeNum("debug2",val2);
}

void lcdShowPopup(const char *msg, lcd::Notice kind) {
  static lcd::PopupQueue queue;
  if (const char* text = queue.next(millis(), msg, kind)) {
    myNex.writeStr("popupMSG.t0.txt", text);
    myNex.writeStr("page popupMSG");
  }
}

void lcdSetTankWaterLvl(uint16_t val) {
  myNex.writeNum("j0.val", val);
}
void lcdTargetState(int val) {
  if (!ready || val == lastTarget) return;
  myNex.writeNum("targetState", val);
  lastTarget = val;
}

void lcdBrewTimerStart(void) {
  if (!ready || lastTimerState == 1) return;
  myNex.writeNum("timerState", 1);
  lastTimerState = 1;
}

void lcdBrewTimerStop(void) {
  if (!ready || lastTimerState == 0) return;
  myNex.writeNum("timerState", 0);
  lastTimerState = 0;
  lastBrewSeconds = -1;
}

void lcdSetBrewTimer(int seconds) {
  if (!ready || lastBrewSeconds == seconds) return;
  myNex.writeNum("activeBrewTime", seconds);
  lastBrewSeconds = seconds;
}

void lcdWarmupStateStop(void) {
  myNex.writeNum("warmupState", 0);
}
