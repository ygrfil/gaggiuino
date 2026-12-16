#include "eeprom_data.h"
#include <FlashStorage_STM32.h>
#include "eeprom_metadata.h"
#include "default_profiles.h"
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
  EEPROM.put(0, record);

  // FlashStorage_STM32::put returns the input even on a programming failure.
  // Refresh its cache from flash before verifying the write.
  eeprom_buffer_fill();
  eepromMetadata_t saved;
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
  if (eepromRecordValid(record)) {
    currentValues = record.values;
    if (record.version == EEPROM_DATA_VERSION) return;
    migrateStockProfilesV13(currentValues);
  } else {
    LOG_INFO("Applying defaults for EEPROM version %d", record.version);
    currentValues = getEepromDefaults();
  }
  eepromWrite(currentValues);
}

eepromValues_t eepromGetCurrentValues() {
  return currentValues;
}

eepromValues_t eepromGetDefaultValues() {
  return getEepromDefaults();
}
