#include "theme.h"
#include "app_config.h"
#include "hw.h"
#include <SD.h>
#include <ArduinoJson.h>

namespace theme {

lv_color_t BG, TILE, PANEL, LINE, TEXT, DIM, ACCENT, ON_ACCENT;
const uint32_t ACCENTS[] = {0xf5c400, 0xff8a00, 0xff3b30, 0xff2bd6, 0x8b5cf6, 0x3fb6ff, 0x22d3a6, 0x7ddc1f};
const int ACCENT_COUNT = sizeof(ACCENTS) / sizeof(ACCENTS[0]);
Deco deco;

// built-in packs, values from docs/mockup.html (.scr.th-*); same keys as SD theme files
static const char *const BUILTIN[][2] = {
    {"std", "{\"name\":\"Standard\"}"},
    {"bau", "{\"name\":\"Baustelle\",\"name_en\":\"Construction\",\"bg\":\"#0d0d0d\",\"tile\":\"#1a1a1a\",\"panel\":\"#141414\","
            "\"line\":\"#3a3520\",\"text\":\"#ffffff\",\"dim\":\"#b9b39a\",\"accent\":\"#f5c400\",\"border\":2,"
            "\"bordercolor\":\"#8a7000\",\"pattern\":\"stripes\"}"},
    {"arc", "{\"name\":\"Arcade\",\"bg\":\"#07060f\",\"tile\":\"#15112a\",\"panel\":\"#0e0b1e\",\"line\":\"#3b2f7a\","
            "\"text\":\"#f4ecff\",\"dim\":\"#9d8fd0\",\"accent\":\"#ff2bd6\",\"glow\":6,\"border\":2,\"bordercolor\":\"accent\"}"},
    {"term", "{\"name\":\"Terminal\",\"bg\":\"#020b04\",\"tile\":\"#06170b\",\"panel\":\"#041008\",\"line\":\"#0f3a1c\","
             "\"text\":\"#7dffa0\",\"dim\":\"#3a9a5a\",\"accent\":\"#3dff6e\",\"border\":1,\"bordercolor\":\"#1f6a34\"}"},
    {"comic", "{\"name\":\"Comic\",\"bg\":\"#fff4c9\",\"tile\":\"#ffffff\",\"panel\":\"#fffbe8\",\"line\":\"#111111\","
              "\"text\":\"#111111\",\"dim\":\"#5a5140\",\"accent\":\"#ff3b30\",\"border\":3,\"bordercolor\":\"#111111\","
              "\"shadow\":[5,5],\"shadowcolor\":\"#111111\",\"pattern\":\"dots\"}"},
};
static const int BUILTIN_N = sizeof(BUILTIN) / sizeof(BUILTIN[0]);

static bool loadPack(const String &key, JsonDocument &d) {
  for (int i = 0; i < BUILTIN_N; i++)
    if (key == BUILTIN[i][0]) return !deserializeJson(d, BUILTIN[i][1]);
  if (key.startsWith("sd:")) {
    File f = SD.open("/themes/" + key.substring(3));
    if (!f) return false;
    bool ok = !deserializeJson(d, f);
    f.close();
    return ok;
  }
  return false;
}

std::vector<Pack> packs() {
  std::vector<Pack> v;
  bool en = cfg::S.lang == "en";
  for (int i = 0; i < BUILTIN_N; i++) {
    JsonDocument d;
    deserializeJson(d, BUILTIN[i][1]);
    v.push_back({BUILTIN[i][0], (en && d["name_en"].is<const char *>()) ? d["name_en"] : d["name"]});
  }
  File root = SD.open("/themes");
  if (root) {
    for (File f = root.openNextFile(); f; f = root.openNextFile()) {
      String n = f.name();
      if (!f.isDirectory() && n.endsWith(".json") && !n.startsWith(".")) {
        JsonDocument d;
        String name = deserializeJson(d, f) ? n : String(d["name"] | n.c_str());
        v.push_back({"sd:" + n, "SD: " + name});
      }
      f.close();
    }
    root.close();
  }
  return v;
}

static bool col(JsonVariantConst v, lv_color_t &out) {
  const char *s = v | "";
  if (s[0] != '#' || strlen(s) != 7) return false;
  out = lv_color_hex(strtoul(s + 1, nullptr, 16));
  return true;
}

uint32_t packAccent(const String &key) {
  JsonDocument d;
  if (!loadPack(key, d)) return 0;
  const char *a = d["accent"] | "";
  if (key == "std") return 0xf5c400;
  return (a[0] == '#' && strlen(a) == 7) ? strtoul(a + 1, nullptr, 16) : 0;
}

bool packHasDesign() { return cfg::S.pack == "std" || !cfg::S.pack.length(); }

void apply() {
  if (cfg::S.light) {  // values from docs/mockup.html (.scr.light)
    BG = lv_color_hex(0xeceae5); TILE = lv_color_hex(0xffffff); PANEL = lv_color_hex(0xf7f6f3);
    LINE = lv_color_hex(0xd4d1ca); TEXT = lv_color_hex(0x1a1b1d); DIM = lv_color_hex(0x6a6d72);
  } else {
    BG = lv_color_hex(0x101113); TILE = lv_color_hex(0x1c1e22); PANEL = lv_color_hex(0x17191c);
    LINE = lv_color_hex(0x2e3135); TEXT = lv_color_hex(0xe8e8e8); DIM = lv_color_hex(0x8a8f98);
  }
  ACCENT = lv_color_hex(cfg::S.accent);
  deco = Deco();
  bool dark = !cfg::S.light;
  JsonDocument d;
  if (!packHasDesign() && loadPack(cfg::S.pack, d)) {  // pack colours override dark/light
    col(d["bg"], BG); col(d["tile"], TILE); col(d["panel"], PANEL); col(d["line"], LINE);
    col(d["text"], TEXT); col(d["dim"], DIM);
    dark = lv_color_luminance(BG) < 128;
    deco.border = d["border"] | 0;
    deco.borderColor = ACCENT;
    if (strcmp(d["bordercolor"] | "accent", "accent")) col(d["bordercolor"], deco.borderColor);
    deco.shadowX = d["shadow"][0] | 0;
    deco.shadowY = d["shadow"][1] | 0;
    deco.shadowColor = lv_color_black();
    col(d["shadowcolor"], deco.shadowColor);
    deco.glow = d["glow"] | 0;
    const char *pt = d["pattern"] | "";
    deco.pattern = !strcmp(pt, "stripes") ? 1 : !strcmp(pt, "dots") ? 2 : 0;
  }
  // readable text on the accent colour: dark on bright accents
  ON_ACCENT = lv_color_luminance(ACCENT) > 140 ? lv_color_hex(0x111111) : lv_color_hex(0xffffff);
  // LVGL default theme: widget colours + the Latin-1 UI font for every widget (umlauts in dialogs, keyboard)
  if (lv_display_t *disp = lv_display_get_default())
    if (hw::fontMid) {
      lv_display_set_theme(disp, lv_theme_default_init(disp, ACCENT, lv_color_hex(0x3fb6ff), dark, hw::fontMid));
      // the top/system layers were styled before the theme existed: give them the UI font too (dialogs)
      lv_obj_set_style_text_font(lv_display_get_layer_top(disp), hw::fontMid, 0);
      lv_obj_set_style_text_font(lv_display_get_layer_sys(disp), hw::fontMid, 0);
    }
}

static lv_draw_buf_t *stripes(lv_color_t a, lv_color_t b) {
  const int N = 32;
  lv_draw_buf_t *db = lv_draw_buf_create(N, N, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
  uint16_t ca = lv_color_to_u16(a), cb = lv_color_to_u16(b);
  for (int r = 0; r < N; r++) {
    uint16_t *p = (uint16_t *)(db->data + r * db->header.stride);
    for (int c = 0; c < N; c++) {
      p[c] = ((r + c) % N) < N / 2 ? ca : cb;  // 45° stripes, seamless when tiled
    }
  }
  return db;
}

const void *hazard() {
  static lv_draw_buf_t *db = nullptr;
  if (!db) db = stripes(lv_color_hex(0xf5c400), lv_color_hex(0x111111));
  return db;
}

const void *pattern() {
  static lv_draw_buf_t *db = nullptr;
  static uint32_t key = 0;
  if (!deco.pattern) return nullptr;
  uint32_t k = deco.pattern << 24 ^ lv_color_to_u32(BG) ^ lv_color_to_u32(ACCENT) << 1;
  if (db && k == key) return db;
  if (db) lv_draw_buf_destroy(db);
  key = k;
  const int N = 24;
  db = lv_draw_buf_create(N, N, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
  uint16_t bg = lv_color_to_u16(BG);
  uint16_t fg = lv_color_to_u16(deco.pattern == 1 ? lv_color_mix(ACCENT, BG, 26) : lv_color_mix(TEXT, BG, 34));
  for (int r = 0; r < N; r++) {
    uint16_t *p = (uint16_t *)(db->data + r * db->header.stride);
    for (int c = 0; c < N; c++) {
      bool on;
      if (deco.pattern == 1) on = ((r + c) % N) < N / 2;     // faint 45° stripes (Baustelle)
      else { int dx = c % 12 - 6, dy = r % 12 - 6; on = dx * dx + dy * dy <= 5; }  // dots (Comic)
      p[c] = on ? fg : bg;
    }
  }
  return db;
}

lv_color_t pageBg(int page) {
  if (!cfg::S.pageColor) return BG;
  static const uint32_t HUES[] = {0x3fb6ff, 0xff8a00, 0x22d3a6, 0xff2bd6, 0x8b5cf6, 0x7ddc1f, 0xff3b30, 0xf5c400};
  return lv_color_mix(lv_color_hex(HUES[page % 8]), BG, 40);  // ~16 % tint as in the mockup
}

}  // namespace theme
