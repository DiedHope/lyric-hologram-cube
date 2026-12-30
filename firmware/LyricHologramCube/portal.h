// The setup page in the browser.
#pragma once
#include "settings.h"

void portalBegin(Settings& settings, bool setupWifi);  // setupWifi = the cube opened its own Wi-Fi
void portalLoop();
bool portalWantsRestart();
