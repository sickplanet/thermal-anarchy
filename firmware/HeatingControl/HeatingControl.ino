#include "src/UnifiedApp.h"

UnifiedApp heatingControl;

void setup() {
  heatingControl.begin();
}

void loop() {
  heatingControl.loop();
}
