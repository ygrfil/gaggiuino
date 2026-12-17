void addPreinfusionPhases();
void addSoakPhase();
void addMainExtractionPhasesAndRamp();
void insertRampPhaseIfNeeded(size_t rampPhaseIndex);
void addFillBasketPhase(float flowRate);
void addPressurePhase(Transition pressure, float flowRestriction, int timeMs, float pressureAbove, float pressureBelow, float shotWeight, float isWaterPumped);
void addFlowPhase(Transition flow, float pressureRestriction, int timeMs, float pressureAbove, float pressureBelow, float shotWeight, float isWaterPumped);
void addPhase(PHASE_TYPE type, Transition target, float restriction, int timeMs, float pressureAbove, float pressureBelow, float shotWeight, float isWaterPumped);
static void cpsInit(eepromValues_t &eepromValues);
