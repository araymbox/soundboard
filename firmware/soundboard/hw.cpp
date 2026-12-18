#include "hw.h"
#include "board_config.h"
#include <SPI.h>
#include <algorithm>
#include <SD.h>
#include <Wire.h>
#include <TAMC_GT911.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>

extern "C" const uint8_t font_ttf_data[];
extern "C" const size_t font_ttf_size;

namespace hw {

lv_font_t *fontSmall = nullptr, *fontMid = nullptr, *fontBig = nullptr;

// vendor values for the 5" IPS panel (Sketches/TFT_Config.h, FNK0115Q_5_0_IPS)
static Arduino_ESP32RGBPanel *rgbPanel = new Arduino_ESP32RGBPanel(
    40 /*DE*/, 41 /*VSYNC*/, 39 /*HSYNC*/, 42 /*PCLK*/,
    45, 48, 47, 21, 14,  // R0..R4
    5, 6, 7, 15, 16, 4,  // G0..G5
    8, 3, 46, 9, 1,      // B0..B4
    0, 4, 4, 8,          // HSYNC polarity, front porch, pulse width, back porch
    0, 4, 4, 8,          // VSYNC polarity, front porch, pulse width, back porch
    1, 13000000);        // PCLK active neg, 13 MHz
static volatile bool flip = false;  // output and touch turned by 180 deg (ADR-038)
static Arduino_RGB_Display *gfx = new Arduino_RGB_Display(LCD_W, LCD_H, rgbPanel, 0, true);
static TAMC_GT911 tp(TP_SDA, TP_SCL, TP_INT, TP_RST, LCD_W, LCD_H);
static uint32_t sdHz = 0;

void logMem(const char *tag) {
  Serial.printf("[mem] %-16s internal free %4u KB | PSRAM free %5u KB, largest %5u KB\n", tag,
                heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024, heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024,
                heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024);
}

// ---------- SD ----------
bool beginSd() {
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  for (uint32_t hz : {40000000u, 20000000u, 10000000u}) {
    if (SD.begin(SD_CS, SPI, hz, "/sd", 20)) { sdHz = hz; break; }
    SD.end();
  }
  if (!sdHz) { Serial.println("[sd] INIT FAILED"); return false; }
  Serial.printf("[sd] ok at %u MHz, %llu MB, used %llu MB\n", sdHz / 1000000, SD.cardSize() / 1048576,
                SD.usedBytes() / 1048576);
  return true;
}
uint32_t sdClockHz() { return sdHz; }

// ---------- LVGL "S:" driver on Arduino SD ----------
static void *fsOpen(lv_fs_drv_t *, const char *path, lv_fs_mode_t mode) {
  String p = String("/") + path;
  File f = SD.open(p, mode == LV_FS_MODE_WR ? FILE_WRITE : FILE_READ);
  if (!f) return nullptr;
  return new File(f);
}
static lv_fs_res_t fsClose(lv_fs_drv_t *, void *fp) { File *f = (File *)fp; f->close(); delete f; return LV_FS_RES_OK; }
static lv_fs_res_t fsRead(lv_fs_drv_t *, void *fp, void *buf, uint32_t n, uint32_t *br) {
  *br = ((File *)fp)->read((uint8_t *)buf, n);
  return LV_FS_RES_OK;
}
static lv_fs_res_t fsSeek(lv_fs_drv_t *, void *fp, uint32_t pos, lv_fs_whence_t w) {
  SeekMode m = w == LV_FS_SEEK_SET ? SeekSet : w == LV_FS_SEEK_CUR ? SeekCur : SeekEnd;
  return ((File *)fp)->seek(pos, m) ? LV_FS_RES_OK : LV_FS_RES_UNKNOWN;
}
static lv_fs_res_t fsTell(lv_fs_drv_t *, void *fp, uint32_t *pos) { *pos = ((File *)fp)->position(); return LV_FS_RES_OK; }
static lv_fs_drv_t fsDrv;

// ---------- touch (polling) + injected test input ----------
struct Pt { int16_t x, y; bool down; };
static Pt injected[128];
static int injN = 0, injPos = 0;
static Pt last = {0, 0, false};           // last reported point (real or injected), for drag tracking
static uint32_t lastTouchMs = 0;
static bool asleep = false, swallow = false;
static bool (*wakePass)(int, int) = nullptr;
static const uint8_t SAVER_PWM = 2;  // of 255 (~1 %): barely visible in a dark room (ADR-040)
static uint8_t brightPct = 80;

static void inj(int x, int y, bool down, int n = 1) {
  while (n-- > 0 && injN < (int)(sizeof injected / sizeof injected[0])) injected[injN++] = {(int16_t)x, (int16_t)y, down};
}

void beginTouch() {
  tp.begin(GT911_ADDR1);
  tp.setRotation(ROTATION_NORMAL);
}

void injectTap(int x, int y) {
  injN = 0; injPos = 0;
  inj(x, y, true, 3);
  inj(x, y, false);
}
void injectSwipe(int dx) {
  injN = 0; injPos = 0;
  int x0 = dx < 0 ? 600 : 200, y = 240;
  for (int i = 0; i <= 8; i++) inj(x0 + dx * i / 8, y, true);
  inj(x0 + dx, y, false);
}
void injectDrag(int x0, int y0, int x1, int y1, int holdEnd) {
  injN = 0; injPos = 0;
  inj(x0, y0, true, 20);  // ~660 ms at 33 ms per read: beyond the 400 ms long press
  for (int i = 1; i <= 15; i++) inj(x0 + (x1 - x0) * i / 15, y0 + (y1 - y0) * i / 15, true);
  inj(x1, y1, true, holdEnd);
  inj(x1, y1, false, 2);
}

bool touchPoint(int &x, int &y) { x = last.x; y = last.y; return last.down; }
void poke() { lastTouchMs = millis(); }
void idleNow() { lastTouchMs = millis() - 3600000UL; }
bool sleeping() { return asleep; }
void setWakePassThrough(bool (*fn)(int, int)) { wakePass = fn; }

static void wake() {
  asleep = false;
  ledcWrite(PIN_BL, (uint32_t)brightPct * 255 / 100);
  Serial.println("[saver] wake");
}

void saverTick(uint8_t minutes, bool busy) {
  if (busy) lastTouchMs = millis();
  if (asleep || !minutes || millis() - lastTouchMs < minutes * 60000UL) return;
  asleep = true;
  ledcWrite(PIN_BL, min<uint32_t>(SAVER_PWM, (uint32_t)brightPct * 255 / 100));  // board stays faintly visible (ADR-024/040)
  Serial.println("[saver] dimmed");
}

static void touchCb(lv_indev_t *, lv_indev_data_t *data) {
  Pt p;
  if (injPos < injN) {
    p = injected[injPos++];
  } else {
    tp.read();
    p.down = tp.isTouched;
    // FNK0115Q mapping: both axes inverted (verified in hwtest); flipped screen: not inverted
    p.x = p.down ? (flip ? constrain((int)tp.points[0].x, 0, LCD_W - 1) : map(tp.points[0].x, LCD_W, 0, 0, LCD_W - 1)) : last.x;
    p.y = p.down ? (flip ? constrain((int)tp.points[0].y, 0, LCD_H - 1) : map(tp.points[0].y, LCD_H, 0, 0, LCD_H - 1)) : last.y;
  }
  last = p;
  if (p.down) {
    lastTouchMs = millis();
    if (asleep) {  // a sound button plays right away, anything else (gear, settings) only wakes (ADR-040)
      wake();
      swallow = !(wakePass && wakePass(p.x, p.y));
    }
  } else {
    swallow = false;
  }
  data->point.x = p.x; data->point.y = p.y;
  data->state = p.down && !swallow ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

// ---------- display ----------
void dumpScreen(int x, int y, int w, int h, bool raw) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) { Serial.println("[dump] no framebuffer"); return; }
  x = constrain(x, 0, LCD_W - 1); y = constrain(y, 0, LCD_H - 1);
  w = constrain(w, 1, LCD_W - x); h = constrain(h, 1, LCD_H - y);
  Serial.printf("DUMP %d %d %d %d\n", x, y, w, h);
  static char line[LCD_W * 4 + 2];
  for (int r = 0; r < h; r++) {
    // dumps show what the user sees (logical orientation)
    for (int c = 0; c < w; c++) {
      int lx = x + c, ly = y + r;
      uint16_t v = flip && !raw ? fb[(LCD_H - 1 - ly) * LCD_W + (LCD_W - 1 - lx)] : fb[ly * LCD_W + lx];
      sprintf(line + c * 4, "%04x", v);
    }
    Serial.println(line);
  }
  Serial.println("END");
}

// 180 deg: reversing the pixel order of a w*h block rotates it by 180 deg; it lands at the mirrored position
static void flushCb(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
  int w = a->x2 - a->x1 + 1, h = a->y2 - a->y1 + 1;
  if (flip) {
    uint16_t *p = (uint16_t *)px;
    std::reverse(p, p + w * h);
    gfx->draw16bitRGBBitmap(LCD_W - 1 - a->x2, LCD_H - 1 - a->y2, p, w, h);
  } else {
    gfx->draw16bitRGBBitmap(a->x1, a->y1, (uint16_t *)px, w, h);
  }
  lv_display_flush_ready(d);
}
static uint32_t tickCb() { return millis(); }
static void logCb(lv_log_level_t, const char *buf) { Serial.print(buf); }

void setFlip(bool on) {
  if (flip == on) return;
  flip = on;
  lv_display_t *d = lv_display_get_default();
  if (d) lv_obj_invalidate(lv_display_get_screen_active(d));  // layers are redrawn with the screen area
}

void setBrightness(uint8_t pct) {
  brightPct = min<uint8_t>(pct, 100);
  if (!asleep) ledcWrite(PIN_BL, (uint32_t)brightPct * 255 / 100);
}

static lv_font_t *makeFont(int px, const lv_font_t *fallback) {
  lv_font_t *f = lv_tiny_ttf_create_data(font_ttf_data, font_ttf_size, px);
  if (f) f->fallback = fallback;  // LV_SYMBOL_* glyphs come from the built-in Montserrat (FontAwesome subset)
  return f ? f : (lv_font_t *)fallback;
}

void beginDisplay() {
  if (!gfx->begin()) Serial.println("[gfx] INIT FAILED");
  ledcAttach(PIN_BL, 20000, 8);
  lv_init();
  lv_tick_set_cb(tickCb);
  lv_log_register_print_cb(logCb);

  lv_fs_drv_init(&fsDrv);
  fsDrv.letter = 'S';
  fsDrv.cache_size = 16384;  // > 4 KB so the per-file cache lands in PSRAM (KNOWN-ISSUES: internal heap)
  fsDrv.open_cb = fsOpen; fsDrv.close_cb = fsClose; fsDrv.read_cb = fsRead;
  fsDrv.seek_cb = fsSeek; fsDrv.tell_cb = fsTell;
  lv_fs_drv_register(&fsDrv);

  static const uint32_t bufPx = LCD_W * 48;
  void *buf1 = heap_caps_malloc(bufPx * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  lv_display_t *disp = lv_display_create(LCD_W, LCD_H);
  lv_display_set_flush_cb(disp, flushCb);
  lv_display_set_buffers(disp, buf1, nullptr, bufPx * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);

  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touchCb);

  fontSmall = makeFont(16, &lv_font_montserrat_14);
  fontMid = makeFont(22, &lv_font_montserrat_20);
  fontBig = makeFont(32, &lv_font_montserrat_32);
}

}  // namespace hw
