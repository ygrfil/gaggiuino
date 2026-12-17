#pragma once

#include "eeprom_metadata.h"

// A second erase sector keeps the last committed settings intact while
// FlashStorage erases and rewrites the primary sector. Commit the CRC last.
namespace settings_backup {
struct Backup {
  eepromMetadata_t record;
  uint32_t crc;
};

#ifdef ARDUINO_ARCH_STM32
constexpr uint32_t address = 0x08040000u;
static_assert(FLASH_END == 0x0807ffffu && FLASH_DATA_SECTOR == FLASH_SECTOR_7,
              "Backup layout requires the 512 KiB F411CE and primary sector 7");
static_assert(FLASH_BASE_ADDRESS >= 0x08060000u, "Invalid primary EEPROM location");

inline void read(Backup& data) {
  std::memcpy(&data, reinterpret_cast<const void*>(address), sizeof(data));
}

inline bool program(const Backup& data) {
  FLASH_EraseInitTypeDef erase{};
  erase.TypeErase = FLASH_TYPEERASE_SECTORS;
  erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;
  erase.Sector = FLASH_SECTOR_6;
  erase.NbSectors = 1;
  uint32_t error;
  if (HAL_FLASH_Unlock() != HAL_OK) return false;
  bool ok = HAL_FLASHEx_Erase(&erase, &error) == HAL_OK;
  for (size_t i = 0; ok && i < sizeof(data); i += sizeof(uint32_t)) {
    uint32_t word;
    std::memcpy(&word, reinterpret_cast<const uint8_t*>(&data) + i, sizeof(word));
    ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, address + i, word) == HAL_OK;
  }
  return HAL_FLASH_Lock() == HAL_OK && ok;
}
#else
inline void read(Backup& data) { EEPROM.readBackup(data); }
inline bool program(const Backup& data) { return EEPROM.writeBackup(data); }
#endif

inline bool load(eepromMetadata_t& record) {
  Backup data;
  read(data);
  if (!eepromRecordValid(data.record) || data.crc != eepromCrc(data.record)) return false;
  std::memcpy(&record, &data.record, sizeof(record));
  return true;
}

inline bool preserve(const eepromMetadata_t& current) {
  Backup data;
  read(data);
  if (!std::memcmp(&data.record, &current, sizeof(current)) && data.crc == eepromCrc(current))
    return true;
  std::memcpy(&data.record, &current, sizeof(current));
  data.crc = eepromCrc(current);
  if (!program(data)) return false;
  Backup saved;
  read(saved);
  return std::memcmp(&saved, &data, sizeof(saved)) == 0;
}
}
