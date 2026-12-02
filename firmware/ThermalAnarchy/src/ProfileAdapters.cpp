#include "Profiles.h"
#include <Arduino.h>

#if defined(HC_PROFILE_CENTRAL) || defined(HC_PROFILE_CENTRAL_SERVER)
#include "Central/App.h"
static CentralApp centralProfileApp;
#endif

#if defined(HC_PROFILE_ROOM)
#include "Room/App.h"
static RoomNodeApp roomProfileApp;
#endif

#if defined(HC_PROFILE_SERVER) || defined(HC_PROFILE_CENTRAL_SERVER)
#include "Server/App.h"
static RoomUnitServerApp serverProfileApp;
#endif

void profileBegin() {
#if defined(HC_PROFILE_CENTRAL)
  centralProfileApp.begin();
#elif defined(HC_PROFILE_ROOM)
  roomProfileApp.begin();
#elif defined(HC_PROFILE_SERVER)
  serverProfileApp.begin();
#elif defined(HC_PROFILE_CENTRAL_SERVER)
  centralProfileApp.begin();
  serverProfileApp.begin();
#endif
}

void profileLoop() {
#if defined(HC_PROFILE_CENTRAL)
  centralProfileApp.loop();
#elif defined(HC_PROFILE_ROOM)
  roomProfileApp.loop();
#elif defined(HC_PROFILE_SERVER)
  serverProfileApp.loop();
#elif defined(HC_PROFILE_CENTRAL_SERVER)
  centralProfileApp.loop();
  serverProfileApp.loop();
#endif
}
