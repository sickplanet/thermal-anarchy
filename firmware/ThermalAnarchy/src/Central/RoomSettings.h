#pragma once
#include <Arduino.h>
#include "HeaterConfig.h"

class RoomSettings {
 public:
  bool set(uint8_t id, float target, float offset);
  HCRoomConfig* find(uint8_t id);
  const HCRoomConfig* find(uint8_t id) const;
  float correctedTemperature(uint8_t id, float raw) const;
  uint8_t count() const { return count_; }
  HCRoomConfig* at(uint8_t i) { return i < count_ ? &rooms_[i] : nullptr; }
  const HCRoomConfig* at(uint8_t i) const { return i < count_ ? &rooms_[i] : nullptr; }
 private:
  HCRoomConfig rooms_[HC_MAX_ROOMS]{};
  uint8_t count_ = 0;
};
