// Settings screen (ADR-032): sidebar with sections as in docs/mockup.html, controls act immediately.
#pragma once

namespace settings {
enum Section { SEC_GENERAL, SEC_SOUND, SEC_IMAGES, SEC_THEME, SEC_ANIM, SEC_EDIT, SEC_SORT, SEC_WIFI, SEC_STATS, SEC_INFO, SEC_COUNT };
void show(int section = -1);  // -1 = last section shown
void back();                  // back to the board (applies pending image/page changes, saves config.json)
bool isShown();
void reload();                // rebuild the open screen (web UI changed settings)
}
