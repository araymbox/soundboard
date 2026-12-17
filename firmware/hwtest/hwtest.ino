// Soundboard v2 - hardware bring-up test for Freenove FNK0115Q (ESP32-S3 N16R8, 5" 800x480 RGB).
// Tests: SD card, GT911 touch (polling), I2S audio (MP3 from SD), PNG grid via LVGL, GIF playback via LVGL.
// Screens (switch with the bottom-right "gear" tile / corner):
//   A  5x3 PNG grid, tap = play sound
//   B  single GIF at native size (scaled down to fit), tap left/right = prev/next
//   C  5x3 grid, GIF where available (else PNG), tap = play sound
// All measurements go to Serial (115200). Serial input 'a'..'d' switches screens, 'p' plays a sound.

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <Wire.h>
#include <Audio.h>
#include <TAMC_GT911.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>
#include <vector>
#include <algorithm>

// not exported by lvgl.h in 9.5 (src/misc/cache/instance/lv_image_cache.h)
extern "C" void lv_image_cache_resize(uint32_t new_size, bool evict_now);
extern "C" void lv_image_cache_drop(const void *src);
extern "C" uint32_t lv_gif_dbg_play_us, lv_gif_dbg_disp_us;  // instrumentation patch in lv_gif.c
// lv_gif_get_size() puts a ~20 KB GIFIMAGE on the stack -> give loopTask room, and read sizes from the header instead
SET_LOOP_TASK_STACK_SIZE(32 * 1024);

// ---------- pins (vendor schematic / examples) ----------
#define PIN_BL 2
#define SD_CS 10
#define SD_MOSI 11
#define SD_SCK 12
#define SD_MISO 13
#define I2S_BCLK 0
#define I2S_LRCLK 18
#define I2S_DOUT 17
#define TP_SDA 19
#define TP_SCL 20
#define TP_RST 38
#define TP_INT 18  // shared with I2S LRCLK: only driven during GT911 reset (address select), then polling

#define LCD_W 800
#define LCD_H 480
#define COLS 5
#define ROWS 3
#define GAP 8

// ---------- display ----------
Arduino_ESP32RGBPanel *rgbPanel = new Arduino_ESP32RGBPanel(
    40 /*DE*/, 41 /*VSYNC*/, 39 /*HSYNC*/, 42 /*PCLK*/,
    45, 48, 47, 21, 14,     // R0..R4
    5, 6, 7, 15, 16, 4,     // G0..G5
    8, 3, 46, 9, 1,         // B0..B4
    0, 4, 4, 8,             // HSYNC polarity, front porch, pulse width, back porch (vendor values, 5" IPS)
    0, 4, 4, 8,             // VSYNC polarity, front porch, pulse width, back porch
    1, 13000000);           // PCLK active neg, PCLK 13 MHz
Arduino_RGB_Display *gfx = new Arduino_RGB_Display(LCD_W, LCD_H, rgbPanel, 0, true);

TAMC_GT911 tp(TP_SDA, TP_SCL, TP_INT, TP_RST, LCD_W, LCD_H);
Audio audio;

// ---------- state ----------
std::vector<String> pngs, gifs, sounds;  // file names (no dir), sorted
static volatile int audioReq = -1;       // sound index requested by UI, consumed by audio task
static volatile uint32_t audioReqMs = 0;
static volatile bool audioDone = false;      // set by audio task when a sound ends
static uint32_t renderCount = 0, gifFrameCount = 0, flushUs = 0, lvUs = 0;
static bool plainTiles = false;  // screen D: no rounded clip corners / border (render cost test)
static int lastGifFrame = -1;
static std::vector<lv_obj_t *> gridGifs;  // GIF objects on screen C
static std::vector<int> gridFrames;
static std::vector<uint8_t *> ramBufs;          // screen D: GIF files held in PSRAM
static std::vector<lv_image_dsc_t *> ramDscs;
static int screenNo = 0, gifIdx = 0;
static lv_obj_t *statusLbl, *touchDot, *gifObj = nullptr, *gifInfo = nullptr;
static int16_t touchX = -1, touchY = -1;

// ---------- helpers ----------
static void logMem(const char *tag) {
  Serial.printf("[mem] %-14s internal free %6u KB | PSRAM free %5u KB, largest block %5u KB\n", tag,
                heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
                heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024,
                heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024);
}

static std::vector<String> listDir(const char *dir, const char *ext) {
  std::vector<String> v;
  File root = SD.open(dir);
  if (!root) return v;
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    String n = f.name();
    if (!f.isDirectory() && n.endsWith(ext) && !n.startsWith(".")) v.push_back(n);
    f.close();
  }
  root.close();
  std::sort(v.begin(), v.end());
  return v;
}

// GIF size variants (ADR-029); entries keep the subfolder so "images/" + name works everywhere.
// Serial 'v' cycles the variant (screen B then shows it unscaled).
static const char *gifVariants[] = {"gif/150x149", "", "gif/124x110"};  // "" = images/ root = 190x149 (ADR-030)
static int gifVariant = 0;
static void loadGifList(int v) {
  gifVariant = v;
  String sub = gifVariants[v];
  gifs = listDir(sub.length() ? ("/images/" + sub).c_str() : "/images", ".gif");
  if (sub.length()) for (auto &g : gifs) g = sub + "/" + g;
  Serial.printf("[gif] variant %s: %d GIFs\n", sub.length() ? sub.c_str() : "images/ (190x149)", (int)gifs.size());
}
static String findGif(const String &png) {  // same base name, .gif
  String g = png.substring(0, png.length() - 4) + ".gif";
  for (auto &x : gifs) if (x == g || x.endsWith("/" + g)) return x;
  return "";
}

// ---------- LVGL glue ----------
static void flushCb(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
  uint32_t t0 = micros();
  gfx->draw16bitRGBBitmap(a->x1, a->y1, (uint16_t *)px, a->x2 - a->x1 + 1, a->y2 - a->y1 + 1);
  flushUs += micros() - t0;
  lv_display_flush_ready(d);
}
static uint32_t refrStartUs = 0, refrUs = 0;
static void renderCb(lv_event_t *) { renderCount++; }
static void refrStartCb(lv_event_t *) { refrStartUs = micros(); }
static void latRefrReady();
static void refrReadyCb(lv_event_t *) { refrUs += micros() - refrStartUs; latRefrReady(); }

static void touchCb(lv_indev_t *, lv_indev_data_t *data) {
  tp.read();
  if (tp.isTouched) {
    // vendor mapping for FNK0115Q: both axes inverted
    touchX = map(tp.points[0].x, LCD_W, 0, 0, LCD_W - 1);
    touchY = map(tp.points[0].y, LCD_H, 0, 0, LCD_H - 1);
    data->point.x = touchX;
    data->point.y = touchY;
    data->state = LV_INDEV_STATE_PRESSED;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

static void logCb(lv_log_level_t, const char *buf) { Serial.print("[lvgl] "); Serial.print(buf); }
static uint32_t tickCb() { return millis(); }

// LVGL file system driver on top of Arduino SD, drive letter 'S'
static void *fsOpen(lv_fs_drv_t *, const char *path, lv_fs_mode_t) {
  File *f = new File(SD.open(String("/") + path, FILE_READ));
  if (!*f) { delete f; return nullptr; }
  return f;
}
static lv_fs_res_t fsClose(lv_fs_drv_t *, void *fp) { File *f = (File *)fp; f->close(); delete f; return LV_FS_RES_OK; }
static lv_fs_res_t fsRead(lv_fs_drv_t *, void *fp, void *buf, uint32_t n, uint32_t *br) { *br = ((File *)fp)->read((uint8_t *)buf, n); return LV_FS_RES_OK; }
static lv_fs_res_t fsSeek(lv_fs_drv_t *, void *fp, uint32_t pos, lv_fs_whence_t w) {
  File *f = (File *)fp;
  SeekMode m = w == LV_FS_SEEK_SET ? SeekSet : w == LV_FS_SEEK_CUR ? SeekCur : SeekEnd;
  return f->seek(pos, m) ? LV_FS_RES_OK : LV_FS_RES_UNKNOWN;
}
static lv_fs_res_t fsTell(lv_fs_drv_t *, void *fp, uint32_t *pos) { *pos = ((File *)fp)->position(); return LV_FS_RES_OK; }
static lv_fs_drv_t fsDrv;
static void fsInit() {
  lv_fs_drv_init(&fsDrv);
  fsDrv.letter = 'S';
  // > 4 KB so the per-file read cache goes to PSRAM (Arduino: allocations <= 4096 B stay internal);
  // with 4 KB, 11 open GIFs left only 12 KB internal RAM and the heap broke
  fsDrv.cache_size = 16384;
  fsDrv.open_cb = fsOpen; fsDrv.close_cb = fsClose; fsDrv.read_cb = fsRead;
  fsDrv.seek_cb = fsSeek; fsDrv.tell_cb = fsTell;
  lv_fs_drv_register(&fsDrv);
}

// ---------- audio task (core 0) ----------
static void audioTask(void *) {
  bool wasRunning = false;
  for (;;) {
    int r = audioReq;
    if (r >= 0) {
      audioReq = -1;
      String p = "/sounds/" + sounds[r];
      audio.stopSong();
      bool ok = audio.connecttoFS(SD, p.c_str());
      Serial.printf("[audio] %s -> %s, start after %u ms\n", p.c_str(), ok ? "ok" : "FAILED", millis() - audioReqMs);
    }
    audio.loop();
    bool run = audio.isRunning();
    if (wasRunning && !run) { Serial.println("[audio] finished"); audioDone = true; }
    wasRunning = run;
    vTaskDelay(1);
  }
}
void audio_info(const char *info) { Serial.printf("[audio-info] %s\n", info); }

static void playSound(int i) {
  if (i < 0 || i >= (int)sounds.size()) return;
  audioReqMs = millis();
  audioReq = i;
}

// ---------- screens ----------
static void showScreen(int n);
static void buildLatency(lv_obj_t *scr, bool preopen);
static void latReset();

static void tileClick(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (i == -2) return;
  if (i < 0) { showScreen(screenNo >= 3 ? 0 : screenNo + 1); return; }
  lv_obj_t *t = (lv_obj_t *)lv_event_get_current_target(e);
  lv_obj_set_style_border_color(t, lv_color_hex(0xf5c400), 0);
  playSound(i);
  Serial.printf("[touch] tile %d at %d,%d (raw %d,%d)\n", i, touchX, touchY, tp.points[0].x, tp.points[0].y);
}
static void tileRelease(lv_event_t *e) {
  lv_obj_set_style_border_color((lv_obj_t *)lv_event_get_current_target(e), lv_color_hex(0x2e3238), 0);
}

static lv_obj_t *makeTile(lv_obj_t *scr, int slot, int soundIdx) {
  int w = (LCD_W - (COLS + 1) * GAP) / COLS, h = (LCD_H - (ROWS + 1) * GAP) / ROWS;
  lv_obj_t *t = lv_obj_create(scr);
  lv_obj_remove_style_all(t);
  lv_obj_set_size(t, w, h);
  lv_obj_set_pos(t, GAP + (slot % COLS) * (w + GAP), GAP + (slot / COLS) * (h + GAP));
  if (!plainTiles) {
    lv_obj_set_style_radius(t, 12, 0);
    lv_obj_set_style_clip_corner(t, true, 0);
  }
  lv_obj_set_style_bg_color(t, lv_color_hex(0x22252a), 0);
  lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(t, plainTiles ? 0 : 3, 0);
  lv_obj_set_style_border_color(t, lv_color_hex(0x2e3238), 0);
  lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(t, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(t, tileClick, LV_EVENT_PRESSED, (void *)(intptr_t)soundIdx);
  lv_obj_add_event_cb(t, tileRelease, LV_EVENT_RELEASED, nullptr);
  return t;
}

static void fillImage(lv_obj_t *img, lv_obj_t *tile) {
  lv_obj_set_size(img, lv_pct(100), lv_pct(100));
  lv_image_set_inner_align(img, LV_IMAGE_ALIGN_COVER);
  lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_center(img);
}

static void addGear(lv_obj_t *scr, const char *txt) {
  lv_obj_t *g = makeTile(scr, COLS * ROWS - 1, -1);
  lv_obj_t *l = lv_label_create(g);
  lv_label_set_text_fmt(l, LV_SYMBOL_SETTINGS "\n%s", txt);
  lv_obj_set_style_text_color(l, lv_color_hex(0xf1f1ee), 0);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
  lv_obj_center(l);
}

static void buildGrid(lv_obj_t *scr, bool useGif, bool fromRam = false) {
  uint32_t t0 = millis();
  int n = std::min((int)pngs.size(), COLS * ROWS - 1);
  int gifCount = 0;
  // GIF screen: buttons that have a GIF first, so all GIFs run on one page
  std::vector<int> order;
  for (int i = 0; i < (int)pngs.size(); i++) if (useGif && findGif(pngs[i]).length()) order.push_back(i);
  for (int i = 0; i < (int)pngs.size(); i++) if (!(useGif && findGif(pngs[i]).length())) order.push_back(i);
  gridGifs.clear(); gridFrames.clear();
  for (int s = 0; s < n; s++) {
    int i = order[s];
    lv_obj_t *t = makeTile(scr, s, i);
    String g = useGif ? findGif(pngs[i]) : "";
    lv_obj_t *img;
    if (g.length()) {
      img = lv_gif_create(t);
      lv_gif_set_color_format(img, LV_COLOR_FORMAT_RGB565);
      uint32_t g0 = millis();
      bool inRam = false;
      if (fromRam) {  // load the whole file into PSRAM, keep >= 1.5 MB free for decoding
        File f = SD.open("/images/" + g);
        uint32_t sz = f.size();
        uint8_t *buf = nullptr;
        if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) > sz + 1536 * 1024) buf = (uint8_t *)ps_malloc(sz);
        if (buf && f.read(buf, sz) == (int)sz) {
          lv_image_dsc_t *d = (lv_image_dsc_t *)calloc(1, sizeof(lv_image_dsc_t));
          d->header.magic = LV_IMAGE_HEADER_MAGIC;
          d->header.cf = LV_COLOR_FORMAT_RAW;
          d->data = buf;
          d->data_size = sz;
          ramBufs.push_back(buf); ramDscs.push_back(d);
          lv_gif_set_src(img, d);
          inRam = true;
        } else if (buf) free(buf);
        f.close();
      }
      if (!inRam) lv_gif_set_src(img, ("S:images/" + g).c_str());
      Serial.printf("[gif-grid] %-36s %s loaded=%d frames=%d open %u ms\n", g.c_str(), inRam ? "RAM" : "SD ",
                    lv_gif_is_loaded(img), lv_gif_get_frame_count(img), millis() - g0);
      gifCount++;
      gridGifs.push_back(img); gridFrames.push_back(-1);
    } else {
      img = lv_image_create(t);
      uint32_t p0 = millis();
      lv_image_set_src(img, ("S:images/" + pngs[i]).c_str());
      Serial.printf("[png] %-36s set_src %u ms\n", pngs[i].c_str(), millis() - p0);
    }
    fillImage(img, t);
  }
  addGear(scr, !useGif ? "GIF" : plainTiles ? "PNG" : "GIF plain");
  Serial.printf("[grid] built %d tiles (%d GIF) in %u ms\n", n, gifCount, millis() - t0);
}

static void loadSingleGif() {
  if (gifs.empty()) return;
  if (gifObj) { lv_obj_delete(gifObj); gifObj = nullptr; }
  lv_obj_t *scr = lv_screen_active();
  String p = "S:images/" + gifs[gifIdx];
  uint16_t w = 0, h = 0;
  File f = SD.open("/images/" + gifs[gifIdx]);
  uint8_t hd[10] = {0};
  f.read(hd, 10);  // GIF logical screen size: bytes 6..9, little endian
  w = hd[6] | hd[7] << 8; h = hd[8] | hd[9] << 8;
  uint32_t sz = f.size(); f.close();
  uint32_t t0 = millis();
  gifObj = lv_gif_create(scr);
  lv_gif_set_color_format(gifObj, LV_COLOR_FORMAT_RGB565);
  lv_gif_set_src(gifObj, p.c_str());
  uint32_t ms = millis() - t0;
  lv_obj_remove_flag(gifObj, LV_OBJ_FLAG_CLICKABLE);
  if (h > LCD_H - 60 || w > LCD_W) {  // scale down to fit, keep aspect
    float s = std::min((LCD_H - 60) / (float)h, LCD_W / (float)w);
    lv_obj_set_size(gifObj, w * s, h * s);
    lv_image_set_inner_align(gifObj, LV_IMAGE_ALIGN_CONTAIN);
  }
  lv_obj_align(gifObj, LV_ALIGN_CENTER, 0, -20);
  lv_obj_move_background(gifObj);
  gifFrameCount = 0; lastGifFrame = -1;
  lv_label_set_text_fmt(gifInfo, "%d/%d  %s  %ux%u  %u KB  frames %d  open %u ms  %s",
                        gifIdx + 1, (int)gifs.size(), gifs[gifIdx].c_str(), w, h, (unsigned)(sz / 1024),
                        lv_gif_get_frame_count(gifObj), (unsigned)ms, lv_gif_is_loaded(gifObj) ? "" : "LOAD FAILED");
  Serial.printf("[gif] %s %ux%u %u KB frames=%d open %u ms loaded=%d\n", gifs[gifIdx].c_str(), w, h,
                (unsigned)(sz / 1024), lv_gif_get_frame_count(gifObj), (unsigned)ms, lv_gif_is_loaded(gifObj));
  logMem("after gif open");
}

static void gifScreenClick(lv_event_t *e) {
  lv_point_t p;
  lv_indev_get_point(lv_indev_active(), &p);
  if (p.x > LCD_W - 160 && p.y > LCD_H - 160) { showScreen(2); return; }
  gifIdx = (gifIdx + (p.x < LCD_W / 2 ? (int)gifs.size() - 1 : 1)) % gifs.size();
  loadSingleGif();
}

static void showScreen(int n) {
  lv_obj_t *old = lv_screen_active();
  lv_obj_t *scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x101113), 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  screenNo = n;
  gifObj = nullptr;
  gridGifs.clear(); gridFrames.clear();
  Serial.printf("\n===== screen %c =====\n", 'A' + n);
  lv_screen_load(scr);
  lv_obj_delete(old);  // frees PNG/GIF objects of the previous screen
  for (auto b : ramBufs) free(b);
  for (auto d : ramDscs) free(d);
  ramBufs.clear(); ramDscs.clear();
  if (n >= 2) lv_image_cache_drop(nullptr);  // free decoded PNGs before loading GIFs
  logMem("screen cleared");
  if (n == 0) buildGrid(scr, false);
  if (n == 2) buildGrid(scr, true);
  plainTiles = (n == 3);
  latReset();
  if (n == 3) buildGrid(scr, true, true);  // plain tiles + GIFs from PSRAM where they fit
  if (n == 4) buildLatency(scr, false);
  if (n == 5) buildLatency(scr, true);
  if (n == 1) {
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scr, gifScreenClick, LV_EVENT_CLICKED, nullptr);
    gifInfo = lv_label_create(scr);
    lv_obj_set_style_text_color(gifInfo, lv_color_hex(0xf1f1ee), 0);
    lv_obj_align(gifInfo, LV_ALIGN_BOTTOM_LEFT, 10, -10);
    lv_obj_t *hint = lv_label_create(scr);
    lv_label_set_text(hint, "< tap left | tap right >        corner: " LV_SYMBOL_SETTINGS " next");
    lv_obj_set_style_text_color(hint, lv_color_hex(0x8d9097), 0);
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 6);
    loadSingleGif();
  }
  logMem("screen built");
}

// ---------- screens E/F: GIF start latency (ADR-028: only the playing button animates) ----------
// E: GIF is opened when the button is pressed.  F: GIFs of the page are opened up front, paused + hidden.
// Serial '0'..'9', 'j' (=10) press slot 0..10 (the GIF buttons come first).
struct LatSlot { lv_obj_t *tile; int idx; String gif; lv_obj_t *g; lv_obj_t *png; };
static bool latHidePng = true;  // hide the static PNG under a playing GIF (else LVGL redraws it every GIF frame)
static std::vector<LatSlot> latSlots;
static int latActive = -1;
static uint32_t latT0 = 0;
static bool latWaitFrame = false;

static void latStop() {
  if (latActive < 0) return;
  LatSlot &s = latSlots[latActive];
  if (s.png) lv_obj_remove_flag(s.png, LV_OBJ_FLAG_HIDDEN);
  if (s.g) {
    if (screenNo == 4) { lv_obj_delete(s.g); s.g = nullptr; }
    else { lv_gif_pause(s.g); lv_obj_add_flag(s.g, LV_OBJ_FLAG_HIDDEN); }
  }
  latActive = -1;
}

static void latPress(int slot) {
  if (slot < 0 || slot >= (int)latSlots.size()) return;
  latStop();
  LatSlot &s = latSlots[slot];
  playSound(s.idx);
  if (!s.gif.length()) return;
  latT0 = micros();
  if (screenNo == 4) {
    s.g = lv_gif_create(s.tile);
    lv_gif_set_color_format(s.g, LV_COLOR_FORMAT_RGB565);
    lv_gif_set_src(s.g, ("S:images/" + s.gif).c_str());
    fillImage(s.g, s.tile);
  } else {
    lv_obj_remove_flag(s.g, LV_OBJ_FLAG_HIDDEN);
    lv_gif_restart(s.g);
    lv_gif_resume(s.g);
  }
  if (latHidePng && s.png) lv_obj_add_flag(s.png, LV_OBJ_FLAG_HIDDEN);
  uint32_t openUs = micros() - latT0;
  Serial.printf("[lat] %c slot %d %-36s open/resume %5.1f ms\n", 'A' + screenNo, slot, s.gif.c_str(), openUs / 1000.0f);
  latActive = slot;
  latWaitFrame = true;
}
static void latRefrReady() {  // called on LV_EVENT_REFR_READY
  if (!latWaitFrame) return;
  latWaitFrame = false;
  Serial.printf("[lat]   first frame on screen after %5.1f ms\n", (micros() - latT0) / 1000.0f);
}
static void latReset() { latSlots.clear(); latActive = -1; latWaitFrame = false; }
static void latTileClick(lv_event_t *e) { latPress((int)(intptr_t)lv_event_get_user_data(e)); }

static void buildLatency(lv_obj_t *scr, bool preopen) {
  uint32_t t0 = millis();
  latSlots.clear(); latActive = -1;
  std::vector<int> order;
  for (int i = 0; i < (int)pngs.size(); i++) if (findGif(pngs[i]).length()) order.push_back(i);
  for (int i = 0; i < (int)pngs.size(); i++) if (!findGif(pngs[i]).length()) order.push_back(i);
  int n = std::min((int)order.size(), COLS * ROWS - 1);
  for (int s = 0; s < n; s++) {
    int i = order[s];
    lv_obj_t *t = makeTile(scr, s, -2);  // -2: handled below, no sound from tileClick
    lv_obj_remove_event_cb(t, tileClick);
    lv_obj_add_event_cb(t, latTileClick, LV_EVENT_PRESSED, (void *)(intptr_t)s);
    lv_obj_t *img = lv_image_create(t);
    lv_image_set_src(img, ("S:images/" + pngs[i]).c_str());
    fillImage(img, t);
    LatSlot ls{t, i, findGif(pngs[i]), nullptr, img};
    if (preopen && ls.gif.length()) {
      uint32_t g0 = millis();
      ls.g = lv_gif_create(t);
      lv_gif_set_color_format(ls.g, LV_COLOR_FORMAT_RGB565);
      lv_gif_set_src(ls.g, ("S:images/" + ls.gif).c_str());
      lv_gif_pause(ls.g);
      fillImage(ls.g, t);
      lv_obj_add_flag(ls.g, LV_OBJ_FLAG_HIDDEN);
      Serial.printf("[lat] pre-open %-36s %u ms\n", ls.gif.c_str(), millis() - g0);
    }
    latSlots.push_back(ls);
  }
  addGear(scr, "A");
  Serial.printf("[lat] page built (%s) in %u ms\n", preopen ? "pre-open" : "open on press", millis() - t0);
}

// ---------- setup ----------
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n\n=== Soundboard v2 hwtest ===");
  Serial.printf("[chip] %s rev %d, %d MHz, flash %u MB, PSRAM %u KB\n", ESP.getChipModel(), ESP.getChipRevision(),
                ESP.getCpuFreqMHz(), ESP.getFlashChipSize() / 1048576, ESP.getPsramSize() / 1024);
  logMem("boot");

  // touch first: GT911 reset drives IO18 (INT) for address select before I2S takes the pin
  tp.begin(GT911_ADDR1);
  tp.setRotation(ROTATION_NORMAL);
  for (uint8_t a : {GT911_ADDR1, GT911_ADDR2}) {
    Wire.beginTransmission(a);
    Serial.printf("[touch] I2C 0x%02X %s\n", a, Wire.endTransmission() == 0 ? "found" : "-");
  }

  // SD: try fastest clock first
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  uint32_t sdHz = 0;
  for (uint32_t hz : {40000000u, 20000000u, 10000000u}) {
    if (SD.begin(SD_CS, SPI, hz, "/sd", 20)) { sdHz = hz; break; }
    SD.end();
  }
  if (!sdHz) {
    Serial.println("[sd] INIT FAILED");
  } else {
    const char *types[] = {"none", "MMC", "SD", "SDHC", "unknown"};
    Serial.printf("[sd] ok at %u MHz, type %s, size %llu MB, used %llu MB\n", sdHz / 1000000,
                  types[std::min((int)SD.cardType(), 4)], SD.cardSize() / 1048576, SD.usedBytes() / 1048576);
    pngs = listDir("/images", ".png");
    loadGifList(0);
    sounds = listDir("/sounds", ".mp3");
    Serial.printf("[sd] %d PNG, %d GIF, %d MP3\n", (int)pngs.size(), (int)gifs.size(), (int)sounds.size());
    // read throughput on the largest GIF
    String big; uint32_t bigSz = 0;
    for (auto &g : gifs) { File f = SD.open("/images/" + g); if (f.size() > bigSz) { bigSz = f.size(); big = g; } f.close(); }
    if (bigSz) {
      uint8_t *buf = (uint8_t *)malloc(16384);
      File f = SD.open("/images/" + big);
      uint32_t t0 = millis(), n = 0;
      while (int r = f.read(buf, 16384)) n += r;
      uint32_t ms = millis() - t0; f.close(); free(buf);
      Serial.printf("[sd] read %s: %u KB in %u ms = %u KB/s\n", big.c_str(), n / 1024, ms, ms ? n / ms : 0);
    }
  }

  // audio
  audio.setPinout(I2S_BCLK, I2S_LRCLK, I2S_DOUT);
  audio.setVolume(10);  // 0..21
  xTaskCreatePinnedToCore(audioTask, "audio", 8192, nullptr, 2, nullptr, 0);

  // display + LVGL
  if (!gfx->begin()) Serial.println("[gfx] INIT FAILED");
  ledcAttach(PIN_BL, 20000, 8);
  ledcWrite(PIN_BL, 204);  // 80 %
  lv_init();
  lv_tick_set_cb(tickCb);
  lv_log_register_print_cb(logCb);
  fsInit();
  lv_image_cache_resize(4 * 1024 * 1024, false);  // decoded PNGs stay in PSRAM
  static const uint32_t bufPx = LCD_W * 48;
  void *buf1 = heap_caps_malloc(bufPx * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  lv_display_t *disp = lv_display_create(LCD_W, LCD_H);
  lv_display_set_flush_cb(disp, flushCb);
  lv_display_set_buffers(disp, buf1, nullptr, bufPx * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_add_event_cb(disp, renderCb, LV_EVENT_RENDER_READY, nullptr);
  lv_display_add_event_cb(disp, refrStartCb, LV_EVENT_REFR_START, nullptr);
  lv_display_add_event_cb(disp, refrReadyCb, LV_EVENT_REFR_READY, nullptr);
  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touchCb);

  // overlay: status line + touch dot
  statusLbl = lv_label_create(lv_layer_top());
  lv_obj_set_style_text_color(statusLbl, lv_color_hex(0x3ccf6e), 0);
  lv_obj_set_style_bg_color(statusLbl, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_opa(statusLbl, LV_OPA_70, 0);
  lv_obj_align(statusLbl, LV_ALIGN_TOP_RIGHT, -4, 2);
  touchDot = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(touchDot);
  lv_obj_set_size(touchDot, 16, 16);
  lv_obj_set_style_radius(touchDot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(touchDot, lv_color_hex(0xff3b30), 0);
  lv_obj_set_style_bg_opa(touchDot, LV_OPA_COVER, 0);
  lv_obj_add_flag(touchDot, LV_OBJ_FLAG_HIDDEN);

  showScreen(0);
  Serial.println("[setup] done");
}

// ---------- loop ----------
void loop() {
  // serial remote: 'a'..'d' = show screen, 'p' = play sound 0 (lets the PC drive the test)
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch >= 'a' && ch <= 'f') showScreen(ch - 'a');
    if (screenNo >= 4 && ch >= '0' && ch <= '9') latPress(ch - '0');
    if (screenNo >= 4 && ch == 'j') latPress(10);
    if (ch == 'v') { loadGifList((gifVariant + 1) % 3); gifIdx = 0; showScreen(screenNo); }
    if (ch == '+' && screenNo == 1) { gifIdx = (gifIdx + 1) % gifs.size(); loadSingleGif(); }
    if (ch == 'h') { latHidePng = !latHidePng; Serial.printf("[lat] hide PNG under GIF: %d\n", latHidePng); }
    if (ch == 'p') playSound(0);
  }
  uint32_t t0 = millis();
  uint32_t u0 = micros();
  lv_timer_handler();
  lvUs += micros() - u0;
  static uint32_t maxLoop = 0;
  maxLoop = std::max(maxLoop, millis() - t0);

  if (audioDone) { audioDone = false; if (screenNo >= 4) latStop(); }
  if (touchX >= 0) {
    lv_obj_remove_flag(touchDot, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(touchDot, touchX - 8, touchY - 8);
  }
  if (screenNo >= 2) {  // sum of frame advances of all GIFs in the grid
    for (size_t k = 0; k < gridGifs.size(); k++) {
      int f = lv_gif_get_current_frame_index(gridGifs[k]);
      if (f != gridFrames[k]) { gifFrameCount++; gridFrames[k] = f; }
    }
  }
  if (screenNo == 1 && gifObj) {
    int f = lv_gif_get_current_frame_index(gifObj);
    if (f != lastGifFrame) { gifFrameCount++; lastGifFrame = f; }
  }

  static uint32_t lastStat = 0;
  if (millis() - lastStat >= 2000) {
    float secs = (millis() - lastStat) / 1000.0f;
    lastStat = millis();
    float fps = renderCount / secs, gfps = gifFrameCount / secs;
    float lvPct = lvUs / (secs * 10000.0f), flPct = flushUs / (secs * 10000.0f), rfPct = refrUs / (secs * 10000.0f);
    renderCount = 0; gifFrameCount = 0; lvUs = 0; flushUs = 0; refrUs = 0;
    Serial.printf("[cpu] GIF_playFrame %.0f %%, disposal %.0f %%\n", lv_gif_dbg_play_us / (secs * 10000.0f), lv_gif_dbg_disp_us / (secs * 10000.0f));
    lv_gif_dbg_play_us = 0; lv_gif_dbg_disp_us = 0;
    Serial.printf("[cpu] lvgl busy %.0f %% = render %.0f %% (flush %.0f %%) + rest (GIF decode, timers) %.0f %%\n", lvPct, rfPct, flPct, lvPct - rfPct);
    lv_label_set_text_fmt(statusLbl, " %c  %d fps%s  PSRAM free %u KB  loop max %u ms ", 'A' + screenNo, (int)fps,
                          screenNo >= 1 ? (String("  gif ") + String(gfps, 1) + "/s").c_str() : "",
                          heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024, maxLoop);
    Serial.printf("[stat] screen %c render %.1f fps, gif frames %.1f/s, loop max %u ms, audio %s, PSRAM free %u KB\n",
                  'A' + screenNo, fps, gfps, maxLoop, audio.isRunning() ? "playing" : "idle",
                  heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
    maxLoop = 0;
  }
  delay(2);
}
