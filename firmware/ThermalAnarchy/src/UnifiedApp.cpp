#include "UnifiedApp.h"
#include <Arduino.h>
#include "FirmwareVersion.h"

extern void profileBegin();
extern void profileLoop();

void UnifiedApp::begin() {
  Serial.begin(115200);
  delay(100);
  Serial.println("\nThermalAnarchy unified firmware");
  Serial.printf("Firmware: %s\n", HC_FIRMWARE_VERSION);
#if defined(HC_PROFILE_CENTRAL)
  Serial.println("Profile: Central");
#elif defined(HC_PROFILE_ROOM)
  Serial.println("Profile: Room");
#elif defined(HC_PROFILE_SERVER)
  Serial.println("Profile: Server");
#elif defined(HC_PROFILE_CENTRAL_SERVER)
  Serial.println("Profile: CentralServer");
#endif
  beginCapabilities();
}

void UnifiedApp::beginCapabilities() {
  profileBegin();
}

void UnifiedApp::loop() {
  loopCapabilities();
}

void UnifiedApp::loopCapabilities() {
  profileLoop();
}
