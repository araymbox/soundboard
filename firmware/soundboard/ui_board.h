// Main board: grid of buttons with pages (ADR-006/025), gear in the bottom-right cell, swipe = page change.
// The same grid serves the edit and sort modes (ADR-032).
#pragma once
#include <lvgl.h>
#include "theme.h"

namespace board {
enum class Mode { Play, Edit, Sort };

void begin();              // loading screen, image cache, board screen
void show();               // load the board screen
void rebuild();            // grid/shape/fit/frame/design changed: rebuild cache + page
void refresh();            // labels/accent/order changed: rebuild the current page only
void setMode(Mode m);      // Edit/Sort stop the running sound
Mode mode();
void press(int buttonIdx); // same as tapping that button (serial test hook)
void gotoPage(int p);
int page();
int pages();
bool playing();            // a sound is running (screensaver stays off)
void applyVolume();        // master volume slider: update the running sound
void offerNewSounds();     // ADR-014 dialog if cfg::newSounds is not empty
void stopAll();            // stop the running sound (web UI)
void playExternal(int buttonIdx);  // play from the web UI
void resetOrderById();     // test hook: buttons sorted by file number again (saved)
extern bool clipCorner;    // round the playing GIF's corners (serial: clip 0|1)
}
