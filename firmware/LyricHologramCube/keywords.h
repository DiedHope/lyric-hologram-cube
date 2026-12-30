// Which words show which picture. A * at the end also matches longer words.
// Order matters: "broken heart" wins over everything, the plain heart is the last choice.
#pragma once
#include "icons.h"

struct Keyword { int8_t icon; const char* words; };

static const Keyword KEYWORDS[] = {
  {ICON_BROKEN_HEART, "broken heartbreak* heartbroken kaputt* zerbrochen* gebrochen* herzschmerz"},
  {ICON_FIRE,  "fire* flame flames burn burns burning burned burnt feuer* flamme* brenn* verbrannt*"},
  {ICON_RAIN,  "rain rains raining rainy raindrop* storm storms stormy regen* regnet gewitter*"},
  {ICON_NIGHT, "night nights midnight tonight moon moonlight star stars starlight nacht nächte* mitternacht mond* stern sterne sternen heutnacht"},
  {ICON_WAVES, "river rivers sea ocean* wave waves meer meere fluss ozean* welle wellen"},
  {ICON_SUN,   "sun sunshine sunrise sunset sunlight summer* sonne sonnen* sommer*"},
  {ICON_TEAR,  "cry cries crying cried tear tears teardrop* weine weinen weint weinst geweint träne* tränen*"},
  {ICON_DISCO, "dance* dancing disco party parties tanz tanze tanzen tanzt tanzfläche feiern"},
  {ICON_CAR,   "car cars drive drives driving drove road roads highway* auto autos fahr fahre fahren fährt straße* strasse* autobahn"},
  {ICON_BIRD,  "fly flying flies flew wing wings bird birds flieg* flügel* vogel vögel"},
  {ICON_HOUSE, "home house houses haus häuser zuhause daheim heim"},
  {ICON_CLOCK, "time clock clocks hour hours minute minutes uhr zeit stunde* minuten sekunde*"},
  {ICON_COINS, "money gold golden cash rich dollar* geld goldene* reich euro"},
  {ICON_SNOW,  "snow* cold ice winter* frozen freezing schnee* kalt kalte* kälte eis"},
  {ICON_CROWN, "king kings queen queens crown könig* krone"},
  {ICON_PHONE, "phone phones telephone call calls calling called telefon* handy anruf* ruf rufst"},
  {ICON_HEART, "love loves loved loving lover lovers heart hearts liebe lieben liebst liebt verliebt* herz herzen"},
};
