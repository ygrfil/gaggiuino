/* 09:32 15/03/2023 - change triggering comment */
#ifndef GAGGIUINO_H
#define GAGGIUINO_H

#include <Arduino.h>
#include <SimpleKalmanFilter.h>
#include <inactivity_tracker.h>

#include "log.h"
#include "eeprom_data/eeprom_data.h"
#include "lcd/lcd.h"
#include "settings_save.h"
#include "peripherals/internal_watchdog.h"
#include "peripherals/pump.h"
#include "peripherals/pressure_sensor.h"
#include "peripherals/peripherals.h"
#include "peripherals/thermocouple.h"
#include "peripherals/temperature_control.h"
#include "sensors_state.h"
#include "system_state.h"
#include "functional/descale.h"
#include "functional/just_do_coffee.h"
#include "functional/predictive_weight.h"
#include "profiling_phases.h"
#include "functional/machine_control.h"
#if defined(LED_NCP5623) || defined(LED_PCA9632)
#include "peripherals/led.h"
#endif
#ifdef TOF_VL53L0X
#include "peripherals/tof.h"
#endif

// Define some const values
#define GET_KTYPE_READ_EVERY    100 // MAX31855 maximum conversion time in ms
#define REFRESH_SCREEN_EVERY    150 // Screen refresh interval (ms)
#define REFRESH_FLOW_EVERY      50 // Flow refresh interval (ms)
#define MACHINE_STANDBY_TIMEOUT_MS 1500000UL // 25 min heater standby
#define MIN_WATER_LVL           10u // Min allowable tank water lvl

enum class PressureUpdate { UNCHANGED, FRESH, RETRYABLE_FAULT };

enum class OPERATION_MODES {
  OPMODE_straight9Bar,
  OPMODE_justPreinfusion,
  OPMODE_justPressureProfile,
  OPMODE_manual,
  OPMODE_preinfusionAndPressureProfile,
  OPMODE_flush,
  OPMODE_descale,
  OPMODE_flowPreinfusionStraight9BarProfiling,
  OPMODE_justFlowBasedProfiling,
  OPMODE_steam,
  OPMODE_FlowBasedPreinfusionPressureBasedProfiling,
  OPMODE_everythingFlowProfiled,
  OPMODE_pressureBasedPreinfusionAndFlowProfile
} ;

#endif
