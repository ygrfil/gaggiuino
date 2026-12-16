/* 09:32 15/03/2023 - change triggering comment */
#ifndef EEPROM_METADATA_H
#define EEPROM_METADATA_H

#include <cstddef>
#include "settings_validation.h"

#define EEPROM_DATA_VERSION 14

// Keep the v13 layout, replacing the final version/timestamp XOR with CRC-32.
struct eepromMetadata_t {
  uint16_t version;
  uint32_t timestamp;
  eepromValues_t values;
  uint32_t checksum;
};

inline uint32_t eepromCrc(const eepromMetadata_t &record) {
  uint32_t crc = UINT32_MAX;
  const auto *bytes = reinterpret_cast<const uint8_t *>(&record);
  for (size_t i = 0; i < offsetof(eepromMetadata_t, checksum); ++i) {
    crc ^= bytes[i];
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
    }
  }
  return ~crc;
}

inline bool eepromRecordValid(const eepromMetadata_t &record) {
  if (record.version == 13) {
    if (record.checksum != (record.timestamp ^ record.version)) return false;
  } else if (record.version != EEPROM_DATA_VERSION || record.checksum != eepromCrc(record)) {
    return false;
  }
  return eepromValuesValid(record.values);
}

// Helpers for the archived pre-v13 schemas.
#define EEPROM_METADATA_T(__eepromValues_tName) \
  {                                             \
    uint16_t version;                           \
    unsigned long timestamp;                    \
    struct __eepromValues_tName values;         \
    uint32_t versionTimestampXOR;               \
  }

#define EEPROM_METADATA_LOADER(__eepromDataVersion, __eepromMetadata_tName, __upgradeSchema_fName)  \
  (eepromValues_t & targetValues)                                                                   \
  {                                                                                                 \
    __eepromMetadata_tName eepromMetadata;                                                          \
    EEPROM.get(0, eepromMetadata);                                                                  \
    uint32_t XOR = eepromMetadata.timestamp ^ eepromMetadata.version;                               \
    if (eepromMetadata.version != __eepromDataVersion || eepromMetadata.versionTimestampXOR != XOR) \
    {                                                                                               \
      return false;                                                                                 \
    }                                                                                               \
    return __upgradeSchema_fName(targetValues, eepromMetadata.values);                              \
  }

extern bool (*legacyEepromDataLoaders[EEPROM_DATA_VERSION])(eepromValues_t &);

#define REGISTER_LEGACY_EEPROM_DATA(version, eepromData_tName, upgradeSchema_fName)       \
  /* declare & define metadata */                                                         \
  struct _eepromMetadata_t_v##version EEPROM_METADATA_T(eepromData_tName);                \
  /* define loader function */                                                            \
  static bool _loadEepromMetadata_v##version                                              \
      EEPROM_METADATA_LOADER(version, _eepromMetadata_t_v##version, upgradeSchema_fName); \
  /* register loader ptr in array */                                                      \
  void __attribute__((constructor)) _registerEepromMetadataLoader_v##version()            \
  {                                                                                       \
    legacyEepromDataLoaders[version] = &_loadEepromMetadata_v##version;                   \
  }

#endif
