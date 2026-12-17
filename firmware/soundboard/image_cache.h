// Button images decoded once, scaled to the button size and stored as RGB565 in PSRAM (ADR-009).
// Rounded corners are baked in (blended with the background), so drawing needs no clip mask.
#pragma once
#include <lvgl.h>

namespace imgcache {
// progress(done, total) is called after each image (e.g. to update a loading screen)
void build(int w, int h, int radius, bool cover, lv_color_t bg, void (*progress)(int, int));
const void *get(int buttonIdx);  // image source for lv_image_set_src, or nullptr (missing / broken)
void clear();
void move(int from, int to);  // keep in step with cfg::move()
lv_color_t color(int buttonIdx);  // dominant image colour (border "Rand aus Bildfarbe")
bool shrinkAll(void (*progress)(int, int), int &changed, int &skipped);  // ADR-012: images > 240 px -> 240 px
}
