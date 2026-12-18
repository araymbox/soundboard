// Hardware + LVGL glue: display, backlight, GT911 touch (polling), SD card, LVGL "S:" file system.
#pragma once
#include <Arduino.h>
#include <lvgl.h>

namespace hw {
bool beginSd();                   // SPI SD card, fastest working clock
uint32_t sdClockHz();
void beginTouch();                // must run before audio takes IO18 (GT911 address select)
void beginDisplay();              // RGB panel, backlight, LVGL display + input + fs driver
void setBrightness(uint8_t pct);  // 0..100
void setFlip(bool on);            // rotate output and touch by 180 deg (full redraw)
void logMem(const char *tag);

// test hooks (serial commands): fake touch input through the normal LVGL input path
void injectTap(int x, int y);
void injectSwipe(int dx);         // dx < 0: finger moves left (next page)
void injectDrag(int x0, int y0, int x1, int y1, int holdEnd);  // long press, move, hold holdEnd reads, release
bool touchPoint(int &x, int &y);  // last reported point; true while pressed (drag tracking)
void poke();                      // count as user activity (screensaver)
void saverTick(uint8_t minutes, bool busy);  // dim after <minutes> idle (0 = off); busy = sound playing
bool sleeping();
// waking touch: if fn(x, y) returns true the touch also acts (sound button), otherwise it only wakes (ADR-040)
void setWakePassThrough(bool (*fn)(int x, int y));
void idleNow();                   // test hook: pretend the last touch was long ago
void dumpScreen(int x, int y, int w, int h, bool raw = false);  // raw: physical panel orientation  // RGB565 framebuffer region as hex over serial (tools/dump_to_png.py)

extern lv_font_t *fontSmall, *fontMid, *fontBig;  // Latin-1 UI fonts (tiny_ttf), symbol fallback built in
}
