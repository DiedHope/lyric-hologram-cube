// Draws everything and fits it to the size of the canvas. Independent of the board.
#pragma once
#include <LovyanGFX.hpp>
#include "lyrics_core.h"

struct Look { int grey; bool showIcons; };

void renderBegin();                                      // loads the fonts, call once
void renderPage(LovyanGFX& c, const Timeline& t, int page, int32_t positionMs, uint32_t clockMs, const Look& look);
void renderNotes(LovyanGFX& c, int count, uint32_t clockMs);
void renderMessage(LovyanGFX& c, const char* title, const char* text);              // \n starts a new row
void renderSetup(LovyanGFX& c, const char* wifiName, const char* wifiPassword);     // with QR code
