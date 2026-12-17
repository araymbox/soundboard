// Colours of the current design and theme pack (ADR-022/033) plus accent colour; set by theme::apply() from the settings.
// Built-in packs use the same JSON format as theme files in /themes/*.json on the SD card.
#pragma once
#include <lvgl.h>
#include <Arduino.h>
#include <vector>

namespace theme {
extern lv_color_t BG, TILE, PANEL, LINE, TEXT, DIM, ACCENT, ON_ACCENT;
extern const uint32_t ACCENTS[];  // presets from docs/mockup.html
extern const int ACCENT_COUNT;

// button decoration of the pack (drawn by LVGL styles, no image-cache impact)
struct Deco {
  int border = 0;            // border width around the button
  lv_color_t borderColor;
  int shadowX = 0, shadowY = 0;  // hard offset shadow (comic)
  lv_color_t shadowColor;
  int glow = 0;              // accent glow width (arcade)
  uint8_t pattern = 0;       // screen background: 0 none, 1 faint stripes, 2 dots
};
extern Deco deco;

struct Pack { String key, name; };
std::vector<Pack> packs();       // built-in + /themes/*.json (key "sd:<file>")
uint32_t packAccent(const String &key);  // accent the pack suggests (0 = keep)
bool packHasDesign();            // dark/light switch applies (only the standard pack)

void apply();                    // from cfg::S (pack, dark/light, accent)
const void *hazard();            // 32x32 yellow/black stripe tile for edit/sort mode backgrounds
const void *pattern();           // background pattern of the pack (nullptr = plain)
lv_color_t pageBg(int page);     // "Farbe pro Seite": background tinted per page (or BG)
}
