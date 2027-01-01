// Looks for new firmware on GitHub and installs it over Wi-Fi.
#pragma once
#include <Arduino.h>

enum UpdateState { UPDATE_UNKNOWN, UPDATE_CHECKING, UPDATE_CURRENT, UPDATE_AVAILABLE, UPDATE_LOADING, UPDATE_DONE, UPDATE_FAILED };
struct UpdateInfo {
  UpdateState state = UPDATE_UNKNOWN;
  String version;   // the newest version, if known
  String problem;
  int percent = 0;
};

void updateBegin();                  // checks one minute after the start and then once a day
void updateCheck();                  // check now
void updateInstall();                // install the version that was found
void updateAutomatic(bool quiet);    // true = may install by itself right now
void updateConfirm(bool restarted);  // call all the time: a new version that runs for a minute is kept
UpdateInfo updateInfo();
bool newerVersion(const char* found, const char* installed);
