#include "image_cache.h"
#include "app_config.h"
#include <Arduino.h>
#include <math.h>
#include <vector>
#include <SD.h>

// Scaled images are also stored on the SD card (/cache/WxH/<id>.565) so the next boot only reads them
// (~25 ms each instead of ~250 ms PNG decode + scale). An entry is valid while the source file's size and
// mtime and all render parameters match.
struct CacheHdr {
  uint32_t magic;
  uint16_t w, h, stride, bg;
  uint8_t radius, cover, pad[2];
  uint32_t srcSize, srcTime;
};
static const uint32_t CACHE_MAGIC = 0x32434253;  // "SBC2" (v2: cover overscan, see build())

namespace imgcache {

static std::vector<lv_draw_buf_t *> bufs;
static std::vector<lv_color_t> doms;  // dominant colour per image ("Rand aus Bildfarbe", ADR-022)

// most frequent saturated colour (4-bit buckets weighted by saturation), else the average
static lv_color_t dominant(const lv_draw_buf_t *db) {
  static uint32_t *hist = (uint32_t *)heap_caps_malloc(4096 * sizeof(uint32_t), MALLOC_CAP_SPIRAM);  // 16 KB, not in DRAM
  memset(hist, 0, 4096 * sizeof(uint32_t));
  int w = db->header.w, h = db->header.h;
  for (int y = 0; y < h; y += 2) {
    const uint16_t *p = (const uint16_t *)(db->data + y * db->header.stride);
    for (int x = 0; x < w; x += 2) {
      uint16_t c = p[x];
      int r = (c >> 11) << 3, g = ((c >> 5) & 63) << 2, b = (c & 31) << 3;
      int mx = max(r, max(g, b)), mn = min(r, min(g, b));
      hist[(r >> 4) << 8 | (g >> 4) << 4 | (b >> 4)] += 1 + (mx - mn) / 8;
    }
  }
  int best = 0;
  for (int i = 1; i < 4096; i++) if (hist[i] > hist[best]) best = i;
  return lv_color_make(((best >> 8) << 4) | 8, (((best >> 4) & 15) << 4) | 8, ((best & 15) << 4) | 8);
}

lv_color_t color(int i) { return i >= 0 && i < (int)doms.size() ? doms[i] : lv_color_hex(0x808080); }

void clear() {
  for (auto *b : bufs) if (b) lv_draw_buf_destroy(b);
  bufs.clear();
  doms.clear();
}

const void *get(int i) { return i >= 0 && i < (int)bufs.size() ? bufs[i] : nullptr; }

void move(int from, int to) {
  int n = bufs.size();
  if (from < 0 || from >= n || to < 0 || to >= n || from == to) return;
  lv_draw_buf_t *b = bufs[from];
  bufs.erase(bufs.begin() + from);
  bufs.insert(bufs.begin() + to, b);
  lv_color_t c = doms[from];
  doms.erase(doms.begin() + from);
  doms.insert(doms.begin() + to, c);
}

static inline uint16_t blend565(uint16_t a, uint16_t b, float t) {  // t = weight of a
  int r = ((a >> 11) & 31) * t + ((b >> 11) & 31) * (1 - t);
  int g = ((a >> 5) & 63) * t + ((b >> 5) & 63) * (1 - t);
  int bl = (a & 31) * t + (b & 31) * (1 - t);
  return (r << 11) | (g << 5) | bl;
}

// anti-aliased rounded corners: pixels outside the corner circle fade into the background colour
static void roundCorners(lv_draw_buf_t *db, int r, lv_color_t bgc) {
  if (r <= 0) return;
  int w = db->header.w, h = db->header.h;
  uint16_t bg = lv_color_to_u16(bgc);
  for (int y = 0; y < r; y++)
    for (int x = 0; x < r; x++) {
      float dx = r - x - 0.5f, dy = r - y - 0.5f;
      float cov = constrain(r - sqrtf(dx * dx + dy * dy) + 0.5f, 0.0f, 1.0f);  // 1 = inside
      if (cov >= 1.0f) continue;
      int xs[2] = {x, w - 1 - x}, ys[2] = {y, h - 1 - y};
      for (int yy : ys)
        for (int xx : xs) {
          uint16_t *p = (uint16_t *)(db->data + yy * db->header.stride) + xx;
          *p = blend565(*p, bg, cov);
        }
    }
}

static lv_draw_buf_t *readCached(const String &path, const CacheHdr &want) {
  File f = SD.open(path);
  if (!f) return nullptr;
  CacheHdr h;
  lv_draw_buf_t *db = nullptr;
  if (f.read((uint8_t *)&h, sizeof h) == sizeof h && !memcmp(&h, &want, offsetof(CacheHdr, pad) + 1) &&
      h.srcSize == want.srcSize && h.srcTime == want.srcTime) {
    bool alpha = h.pad[0] == 1;
    size_t n = (size_t)h.stride * h.h * (alpha ? 3 : 2) / 2;  // RGB565A8: alpha plane (stride/2 per row) follows
    db = lv_draw_buf_create(h.w, h.h, alpha ? LV_COLOR_FORMAT_RGB565A8 : LV_COLOR_FORMAT_RGB565, h.stride);
    if (db && f.read(db->data, n) != n) { lv_draw_buf_destroy(db); db = nullptr; }
  }
  f.close();
  return db;
}

static void writeCached(const String &dir, const String &path, CacheHdr h, lv_draw_buf_t *db) {
  if (!SD.exists(dir)) { SD.mkdir("/cache"); SD.mkdir(dir); }
  String tmp = path + ".tmp";
  File f = SD.open(tmp, FILE_WRITE);
  if (!f) return;
  h.stride = db->header.stride;
  size_t n = (size_t)h.stride * h.h * (h.pad[0] == 1 ? 3 : 2) / 2;
  bool ok = f.write((uint8_t *)&h, sizeof h) == sizeof h && f.write(db->data, n) == n;
  f.close();
  SD.remove(path);
  if (!ok || !SD.rename(tmp, path)) { SD.remove(tmp); Serial.printf("[img] cache write failed: %s\n", path.c_str()); }
}

// round buttons: the image's corners lie outside the round tile, so they must be transparent (page colours and
// patterns show there). Copy RGB565 into RGB565A8 with an anti-aliased circular alpha mask.
static lv_draw_buf_t *toCircleAlpha(lv_draw_buf_t *src) {
  int w = src->header.w, h = src->header.h;
  lv_draw_buf_t *db = lv_draw_buf_create(w, h, LV_COLOR_FORMAT_RGB565A8, LV_STRIDE_AUTO);
  if (!db) return src;
  uint32_t st = db->header.stride;
  uint8_t *am = db->data + st * h;
  float cx = w / 2.0f, cy = h / 2.0f, r = min(w, h) / 2.0f;
  for (int y = 0; y < h; y++) {
    memcpy(db->data + y * st, src->data + y * src->header.stride, w * 2);
    for (int x = 0; x < w; x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      am[y * (st / 2) + x] = (uint8_t)(constrain(r - sqrtf(dx * dx + dy * dy) + 0.5f, 0.0f, 1.0f) * 255);
    }
  }
  lv_draw_buf_destroy(src);
  return db;
}

void build(int w, int h, int radius, bool cover, lv_color_t bg, void (*progress)(int, int)) {
  bool circle = radius * 2 >= min(w, h) - 1;
  clear();
  // one directory per render variant (ADR-032), so switching design/shape/fit back is fast
  char dirc[48];
  snprintf(dirc, sizeof dirc, "/cache/%dx%d_%04x_r%d_%c%s", w, h, lv_color_to_u16(bg), radius, cover ? 'c' : 'f', circle ? "a" : "");
  String dir = dirc;
  int fromDisk = 0;
  uint32_t t0 = millis();
  lv_obj_t *canvas = lv_canvas_create(lv_layer_sys());
  lv_obj_add_flag(canvas, LV_OBJ_FLAG_HIDDEN);
  int n = cfg::buttons.size(), ok = 0;
  bufs.assign(n, nullptr);
  doms.assign(n, lv_color_hex(0x808080));
  for (int i = 0; i < n; i++) {
    const String &src = cfg::buttons[i].image;
    CacheHdr ch{CACHE_MAGIC, (uint16_t)w, (uint16_t)h, 0, lv_color_to_u16(bg), (uint8_t)radius, (uint8_t)cover, {(uint8_t)(circle ? 1 : 0), 0}, 0, 0};
    String cpath = dir + "/" + cfg::buttons[i].id + ".565";
    if (src.length()) {
      File sf = SD.open("/" + src.substring(2));  // "S:images/x" -> "/images/x"
      if (sf) { ch.srcSize = sf.size(); ch.srcTime = (uint32_t)sf.getLastWrite(); sf.close(); }
      ch.stride = lv_draw_buf_width_to_stride(w, circle ? LV_COLOR_FORMAT_RGB565A8 : LV_COLOR_FORMAT_RGB565);
      if (lv_draw_buf_t *cached = readCached(cpath, ch)) {
        bufs[i] = cached;
        doms[i] = dominant(cached);
        ok++; fromDisk++;
        if (progress) progress(i + 1, n);
        continue;
      }
    }
    lv_image_header_t hdr;
    if (src.length() && lv_image_decoder_get_info(src.c_str(), &hdr) == LV_RESULT_OK && hdr.w && hdr.h) {
      lv_draw_buf_t *db = lv_draw_buf_create(w, h, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
      if (db) {
        lv_canvas_set_draw_buf(canvas, db);
        lv_canvas_fill_bg(canvas, bg, LV_OPA_COVER);
        lv_layer_t layer;
        lv_canvas_init_layer(canvas, &layer);
        lv_draw_image_dsc_t d;
        lv_draw_image_dsc_init(&d);
        d.src = src.c_str();
        d.header = hdr;
        float sx = (float)w / hdr.w, sy = (float)h / hdr.h;
        // cover: overscan by ~2 px so the anti-aliased image edge (blended with transparent black) is cut off
        float s = cover ? max(sx, sy) * (1.0f + 3.0f / min(w, h)) : min(sx, sy);
        d.scale_x = d.scale_y = (int32_t)lroundf(s * LV_SCALE_NONE);
        d.pivot.x = hdr.w / 2;
        d.pivot.y = hdr.h / 2;
        d.antialias = 1;
        lv_area_t a;
        a.x1 = (w - (int)hdr.w) / 2;
        a.y1 = (h - (int)hdr.h) / 2;
        a.x2 = a.x1 + hdr.w - 1;
        a.y2 = a.y1 + hdr.h - 1;
        lv_draw_image(&layer, &d, &a);
        lv_canvas_finish_layer(canvas, &layer);
        if (circle) db = toCircleAlpha(db);
        else roundCorners(db, radius, bg);
        writeCached(dir, cpath, ch, db);
        bufs[i] = db;
        doms[i] = dominant(db);
        ok++;
      }
    } else if (src.length()) {
      Serial.printf("[img] cannot read %s\n", src.c_str());
    }
    if (progress) progress(i + 1, n);
  }
  lv_obj_delete(canvas);
  Serial.printf("[img] cache %dx%d: %d/%d images (%d from SD cache) in %u ms (%u KB)\n", w, h, ok, n, fromDisk, millis() - t0,
                (unsigned)(ok * w * h * (circle ? 3 : 2) / 1024));
}

}  // namespace imgcache

// ---------- "Alle Bilder verkleinern" (ADR-012/033) ----------
extern "C" unsigned lodepng_encode32(unsigned char **out, size_t *outsize, const unsigned char *image, unsigned w, unsigned h);

namespace imgcache {

static const int SHRINK_MAX = 240;

// decode with the LVGL decoders, draw scaled into an ARGB8888 canvas, encode as PNG (JPG has no encoder here:
// a shrunk JPG becomes a PNG with the same base name)
static bool shrinkOne(const String &file) {
  String src = "S:images/" + file;
  lv_image_header_t hdr;
  if (lv_image_decoder_get_info(src.c_str(), &hdr) != LV_RESULT_OK || !hdr.w || !hdr.h) return false;
  float s = (float)SHRINK_MAX / max(hdr.w, hdr.h);
  int w = max(1, (int)lroundf(hdr.w * s)), h = max(1, (int)lroundf(hdr.h * s));
  lv_draw_buf_t *db = lv_draw_buf_create(w, h, LV_COLOR_FORMAT_ARGB8888, LV_STRIDE_AUTO);
  if (!db) return false;
  lv_obj_t *canvas = lv_canvas_create(lv_layer_sys());
  lv_obj_add_flag(canvas, LV_OBJ_FLAG_HIDDEN);
  lv_canvas_set_draw_buf(canvas, db);
  lv_canvas_fill_bg(canvas, lv_color_black(), LV_OPA_TRANSP);
  lv_layer_t layer;
  lv_canvas_init_layer(canvas, &layer);
  lv_draw_image_dsc_t d;
  lv_draw_image_dsc_init(&d);
  d.src = src.c_str();
  d.header = hdr;
  d.scale_x = d.scale_y = (int32_t)lroundf(s * LV_SCALE_NONE);
  d.pivot.x = hdr.w / 2;
  d.pivot.y = hdr.h / 2;
  d.antialias = 1;
  lv_area_t a;
  a.x1 = (w - (int)hdr.w) / 2;
  a.y1 = (h - (int)hdr.h) / 2;
  a.x2 = a.x1 + hdr.w - 1;
  a.y2 = a.y1 + hdr.h - 1;
  lv_draw_image(&layer, &d, &a);
  lv_canvas_finish_layer(canvas, &layer);
  lv_obj_delete(canvas);
  // BGRA (LVGL) -> RGBA (PNG)
  uint8_t *rgba = (uint8_t *)heap_caps_malloc((size_t)w * h * 4, MALLOC_CAP_SPIRAM);
  bool ok = false;
  if (rgba) {
    for (int y = 0; y < h; y++) {
      const uint8_t *p = db->data + y * db->header.stride;
      uint8_t *q = rgba + (size_t)y * w * 4;
      for (int x = 0; x < w; x++, p += 4, q += 4) { q[0] = p[2]; q[1] = p[1]; q[2] = p[0]; q[3] = p[3]; }
    }
    unsigned char *png = nullptr;
    size_t len = 0;
    if (!lodepng_encode32(&png, &len, rgba, w, h) && png) {
      int dot = file.lastIndexOf('.');
      String out = "/images/" + file.substring(0, dot) + ".png", tmp = "/images/.shrink.tmp";
      File f = SD.open(tmp, FILE_WRITE);
      if (f) {
        ok = f.write(png, len) == len;
        f.close();
        if (ok) {
          SD.remove("/images/" + file);
          SD.remove(out);
          ok = SD.rename(tmp, out);
        } else SD.remove(tmp);
      }
      lv_free(png);
    }
    heap_caps_free(rgba);
  }
  lv_draw_buf_destroy(db);
  Serial.printf("[img] shrink %s %ux%u -> %dx%d %s\n", file.c_str(), hdr.w, hdr.h, w, h, ok ? "ok" : "FAILED");
  return ok;
}

bool shrinkAll(void (*progress)(int, int), int &changed, int &skipped) {
  changed = skipped = 0;
  std::vector<String> todo;
  for (auto &f : cfg::imageFiles) {
    String l = f;
    l.toLowerCase();
    if (l.endsWith(".gif")) { skipped++; continue; }  // animated GIFs are skipped (ADR-023)
    lv_image_header_t hdr;
    if (lv_image_decoder_get_info(("S:images/" + f).c_str(), &hdr) == LV_RESULT_OK && max(hdr.w, hdr.h) > SHRINK_MAX)
      todo.push_back(f);
  }
  int n = todo.size();
  for (int i = 0; i < n; i++) {
    if (shrinkOne(todo[i])) changed++;
    if (progress) progress(i + 1, n);
  }
  Serial.printf("[img] shrink all: %d changed, %d GIFs skipped\n", changed, skipped);
  return changed == n;
}

}  // namespace imgcache
