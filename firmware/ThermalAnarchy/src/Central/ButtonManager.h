#pragma once
#include <Arduino.h>
#include "BoardPins.h"

class ButtonManager {
 public:
  enum Button : uint8_t { NONE, UP, DOWN, LEFT, RIGHT, OK, BACK };
  void begin();
  Button poll(); // debounced pressed-edge event; one event per press
 private:
  static constexpr uint8_t COUNT=6;
  const uint8_t pins_[COUNT]={PIN_BTN_UP,PIN_BTN_DOWN,PIN_BTN_LEFT,PIN_BTN_RIGHT,PIN_BTN_OK,PIN_BTN_BACK};
  bool stable_[COUNT]{};
  bool lastRead_[COUNT]{};
  uint32_t changedAt_[COUNT]{};
};
