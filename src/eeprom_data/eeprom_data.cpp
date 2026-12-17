#include "eeprom_data.h"
#include <FlashStorage_STM32.h>
#include "eeprom_metadata.h"
#include "default_profiles.h"
#include "settings_backup.h"
#include "../log.h"

bool (*legacyEepromDataLoaders[EEPROM_DATA_VERSION])(eepromValues_t &);

namespace {
  static_assert(sizeof(eepromMetadata_t) == 1052, "Update the v13 migration before changing the layout");
  static_assert(sizeof(eepromMetadata_t) <= E2END + 1, "EEPROM settings exceed flash buffer");
  eepromValues_t currentValues;
}

bool eepromWrite(const eepromValues_t &values) {
  if (!eepromValuesValid(values)) {
    LOG_ERROR("Data out of range");
    return false;
  }

  eepromMetadata_t record{};
  record.version = EEPROM_DATA_VERSION;
  record.timestamp = millis();
  record.values = values;
  record.checksum = eepromCrc(record);
  eepromMetadata_t saved;
  EEPROM.get(0, saved);
  if (eepromRecordValid(saved) && !settings_backup::preserve(saved)) {
    LOG_ERROR("Settings backup failed");
    return false;
  }
  EEPROM.put(0, record);

  // FlashStorage_STM32::put returns the input even on a programming failure.
  // Refresh its cache from flash before verifying the write.
  eeprom_buffer_fill();
  EEPROM.get(0, saved);
  if (std::memcmp(&saved, &record, sizeof(record)) != 0) {
    LOG_ERROR("EEPROM verification failed");
    return false;
  }
  currentValues = values;
  return true;
}

void eepromInit() {
  eepromMetadata_t record;
  EEPROM.get(0, record);
  if (eepromRecordValid(record) || settings_backup::load(record)) {
    currentValues = record.values;
    // A valid v14 record stays read-only at boot. The next explicit save
    // persists the corrected exits along with the user's settings.
    updateManualSoaks(currentValues);
    if (record.version == EEPROM_DATA_VERSION) return;
    migrateStockProfilesV13(currentValues);
  } else {
    LOG_INFO("Applying defaults for EEPROM version %d", record.version);
    currentValues = getEepromDefaults();
  }
  if (!eepromWrite(currentValues)) LOG_ERROR("Boot settings not persisted");
}

eepromValues_t eepromGetCurrentValues() {
  return currentValues;
}

eepromValues_t eepromGetDefaultValues() {
  return getEepromDefaults();
}

// Compare the validated candidate with the actual flash record. A matching
// v13 payload still needs migration. Padding and name tails are not settings.
static inline bool eepromAlreadySaved(const eepromMetadata_t &record, const eepromValues_t &values) {
  if (record.version != EEPROM_DATA_VERSION || !eepromRecordValid(record)) return false;
  const auto &saved = record.values;
  for (int i = 0; i < MAX_PROFILES; ++i) {
    if (!sameProfile(saved.profiles[i], values.profiles[i])) return false;
  }
  return saved.steamSetPoint == values.steamSetPoint && saved.offsetTemp == values.offsetTemp &&
    saved.hpwr == values.hpwr && saved.mainDivider == values.mainDivider &&
    saved.brewDivider == values.brewDivider && saved.activeProfile == values.activeProfile &&
    saved.powerLineFrequency == values.powerLineFrequency && saved.lcdSleep == values.lcdSleep &&
    saved.warmupState == values.warmupState && saved.homeOnShotFinish == values.homeOnShotFinish &&
    saved.brewDeltaState == values.brewDeltaState && saved.basketPrefill == values.basketPrefill &&
    saved.scalesF1 == values.scalesF1 && saved.scalesF2 == values.scalesF2 &&
    saved.pumpFlowAtZero == values.pumpFlowAtZero && saved.ledState == values.ledState &&
    saved.ledDisco == values.ledDisco && saved.ledR == values.ledR &&
    saved.ledG == values.ledG && saved.ledB == values.ledB;
}

// Explicit page and profile saves only. Boot and factory reset continue
// through the original verified write path.
bool eepromSaveIfChanged(const eepromValues_t &values) {
  if (!eepromValuesValid(values)) return false;
  eepromMetadata_t saved;
  eeprom_buffer_fill();
  EEPROM.get(0, saved);
  if (!eepromAlreadySaved(saved, values)) return eepromWrite(values);
  currentValues = saved.values;
  return true;
}
