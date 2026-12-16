/* 09:32 15/03/2023 - change triggering comment */
#ifndef LCD_H
#define LCD_H

#include <EasyNextionLibrary.h>
#include "lcd_protocol.h"
#include "../../lib/Common/system_state.h"

extern volatile NextionPage lcdCurrentPageId;
extern volatile NextionPage lcdLastCurrentPageId;

void lcdInit(void);
bool lcdReady(void);
void lcdUploadProfile(eepromValues_t &eepromCurrentValues);
void lcdUploadCfg(eepromValues_t &eepromCurrentValues);
void uploadPageCfg(eepromValues_t &eepromCurrentValues, SystemState &sys);
void lcdListen(void);
void lcdWakeUp(void);
bool lcdConsumeUserActivity(void);

bool lcdFetchCurrentProfile(eepromValues_t & settings);
bool lcdFetchLed(eepromValues_t & settings);
bool lcdFetchPage(eepromValues_t &settings, NextionPage page, int targetProfile);
bool lcdGetSelectedProfile(uint8_t &profile);
bool lcdGetPreinfusionFlowState(bool &state);
bool lcdGetProfileFlowState(bool &state);
bool lcdGetTransitionFlowState(bool &state);
int lcdGetSelectedOperationalMode(void);
bool lcdGetManualFlowVol(int &tenths);
void lcdResetManualFlow();

void lcdSetDescaleCycle(int cycle);
void lcdSetPressure(float val);
void lcdSetTemperature(uint16_t val);
void lcdSetTemperatureDecimal(uint16_t val);
void lcdTargetState(int val);
void lcdSetWeight(float val);
void lcdSetFlow(int val);
void lcdSetUpTime(uint32_t seconds);
void lcdSetTankWaterLvl(uint16_t val);

void lcdShowDebug(int val1, int val2);
void lcdShowPopup(const char *msg);

void lcdBrewTimerStart(void);
void lcdBrewTimerStop(void);
void lcdSetBrewTimer(int seconds);
void lcdWarmupStateStop(void);

/* Triggers */
void lcdSaveSettingsTrigger(void);
void lcdScalesTareTrigger(void);
void lcdHomeScreenScalesTrigger(void);
void lcdBrewGraphScalesTareTrigger(void);
void lcdRefreshElementsTrigger(void);
void lcdQuickProfileSwitch(void);
void lcdSaveProfileTrigger(void);
void lcdResetSettingsTrigger(void);
void lcdLoadDefaultProfileTrigger(void);

#endif
