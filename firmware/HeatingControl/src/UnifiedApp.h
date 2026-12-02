#pragma once

#include "Profiles.h"
#include <HeatingCore.h>

class UnifiedApp {
public:
  void begin();
  void loop();

private:
  void beginCapabilities();
  void loopCapabilities();
};
