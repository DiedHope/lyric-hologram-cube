#pragma once
#include "boards.h"

#define FIRMWARE_VERSION "0.2.0"

// Here the cube looks for new versions. Change it if you publish your own firmware.
#define UPDATE_FOLDER "https://raw.githubusercontent.com/DiedHope/lyric-hologram-cube/main/docs/firmware/"

#define SETUP_WIFI_NAME "Lyric-Cube-Setup"
#define HOST_NAME       "lyric-cube"     // http://lyric-cube.local
#define REDIRECT_URI    "http://127.0.0.1:8000/callback"
#define SPOTIFY_SCOPE   "user-read-currently-playing user-read-playback-state"
#define USER_AGENT      "LyricHologramCube/" FIRMWARE_VERSION " (personal hobby project)"

#define POLL_MS 4000      // how often Spotify is asked
