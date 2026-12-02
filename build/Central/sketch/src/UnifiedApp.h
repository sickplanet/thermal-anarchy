#line 1 "D:\\repos\\HeaterControl\\firmware\\HeatingControl\\src\\UnifiedApp.h"
#pragma once

#include "Profiles.h"
#include "FirmwareVersion.h"
#include <HeatingCore.h>

class UnifiedApp {
public:
  void begin();
  void loop();

private:
  void beginCapabilities();
  void loopCapabilities();
};
