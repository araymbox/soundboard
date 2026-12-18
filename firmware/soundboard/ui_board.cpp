#include "ui_board.h"
#include "ui_settings.h"
#include "ui_editor.h"
#include "board_config.h"
#include "app_config.h"
#include "audio_player.h"
#include "image_cache.h"
#include "i18n.h"
#include "hw.h"
#include "stats.h"
#include <Arduino.h>
#include <vector>

namespace board {
bool clipCorner = true;

struct Tile {
  lv_obj_t *obj, *img, *bar;  // bar: progress bar, or the ring container (4 edge bars / arc)
  lv_obj_t *eq;               // equalizer bar container (nullptr if off)
  int idx;
};

static lv_obj_t *scr = nullptr;
static std::vector<Tile> tiles;  // tiles of the current page
static Mode curMode = Mode::Play;
static int curPage = 0, tileW = 150, tileH = 149, radius = 12, offX = 0, offY = 0;
// button image area: whole tile (frame off) or inset card (frame on, ADR-032)
static int imgW = 150, imgH = 149, imgRadius = 12, imgY = 0;
static lv_color_t imgBg;
static int playIdx = -1;         // button whose sound was started last
static uint32_t playSeq = 0;     // its player sequence number
static lv_obj_t *playGif = nullptr;
static uint32_t gifT0 = 0;
static bool gifWaitFrame = false;

// sort mode drag state
static bool dragging = false, dragStartPending = false, sortDirty = false;
static int dragFrom = -1, dragTarget = -1;
static std::vector<int> order;   // virtual order while dragging (empty = real order)
static lv_obj_t *ghost = nullptr;
static uint32_t edgeSince = 0;

static const int FRAME_PAD = 5, LABEL_H = 24, EDGE = 30, RING_W = 5;

static int perPage() { return cfg::S.cols * cfg::S.rows - 1; }
int pages() { return max(1, ((int)cfg::buttons.size() + perPage() - 1) / perPage()); }
int page() { return curPage; }
Mode mode() { return curMode; }
static int idxAt(int pos) { return order.empty() ? pos : order[pos]; }

static void computeLayout() {
  tileW = (LCD_W - GRID_GAP * (cfg::S.cols + 1)) / cfg::S.cols;
  tileH = (LCD_H - GRID_GAP * (cfg::S.rows + 1)) / cfg::S.rows;
  offX = (LCD_W - (cfg::S.cols * tileW + (cfg::S.cols - 1) * GRID_GAP)) / 2;
  offY = (LCD_H - (cfg::S.rows * tileH + (cfg::S.rows - 1) * GRID_GAP)) / 2;
  uint8_t sh = cfg::S.shape;
  bool circle = sh == cfg::SHAPE_CIRCLE || sh == cfg::SHAPE_ARCADE;
  radius = sh == cfg::SHAPE_SQUARE ? 0 : circle ? LV_RADIUS_CIRCLE : max(8, tileW / 12);
  if (circle) {  // round buttons (mockup .sh-circle): round image inside a round tile, label as a pill on top
    int pad = sh == cfg::SHAPE_ARCADE ? 8 : FRAME_PAD;
    imgW = imgH = min(tileW, tileH) - 2 * pad;
    imgRadius = imgW / 2;
    imgBg = theme::TILE;
    imgY = (tileH - imgH) / 2;
  } else if (cfg::S.frame) {
    imgW = tileW - 2 * FRAME_PAD;
    imgH = tileH - 2 * FRAME_PAD - (cfg::S.labels ? LABEL_H : 0);
    imgRadius = sh == cfg::SHAPE_SQUARE ? 0 : 8;
    imgBg = theme::TILE;
    imgY = FRAME_PAD;
  } else {
    imgW = tileW; imgH = tileH; imgRadius = radius; imgBg = theme::BG; imgY = 0;
  }
}

static Tile *tileFor(int idx) {
  for (auto &t : tiles) if (t.idx == idx) return &t;
  return nullptr;
}

// ---------- playing visuals: progress bar + GIF (ADR-028: only the playing button animates) ----------
static bool circleShape() { return cfg::S.shape == cfg::SHAPE_CIRCLE || cfg::S.shape == cfg::SHAPE_ARCADE; }

static void setProgress(Tile *t, float p) {
  if (!cfg::S.ring) {
    int w = (int)(p * tileW);
    if (lv_obj_get_width(t->bar) != w) lv_obj_set_width(t->bar, w);
    return;
  }
  if (circleShape()) {  // ring = arc around the round button
    lv_obj_t *arc = lv_obj_get_child(t->bar, 0);
    int v = (int)(p * 1000);
    if (lv_arc_get_value(arc) != v) lv_arc_set_value(arc, v);
    return;
  }
  // ring around a rectangular button: four edge bars filled clockwise from the top-left corner
  int len[4] = {tileW, tileH, tileW, tileH}, tot = 2 * (tileW + tileH);
  int done = (int)(p * tot);
  for (int i = 0; i < 4; i++) {
    lv_obj_t *e = lv_obj_get_child(t->bar, i);
    int f = constrain(done, 0, len[i]);
    done -= len[i];
    bool hor = i % 2 == 0;
    if (hor) { if (lv_obj_get_width(e) != f) lv_obj_set_width(e, f); }
    else if (lv_obj_get_height(e) != f) lv_obj_set_height(e, f);
    if (i == 1) lv_obj_set_y(e, 0);
    if (i == 2) lv_obj_set_x(e, tileW - f);
    if (i == 3) lv_obj_set_y(e, tileH - f);
  }
}

static void stopVisual() {
  if (playGif) { lv_obj_delete(playGif); playGif = nullptr; }
  if (Tile *t = tileFor(playIdx)) {
    lv_obj_remove_flag(t->img, LV_OBJ_FLAG_HIDDEN);
    setProgress(t, 0);
    lv_obj_add_flag(t->bar, LV_OBJ_FLAG_HIDDEN);
    if (t->eq) lv_obj_add_flag(t->eq, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_clip_corner(t->obj, false, 0);
  }
}

static void startVisual() {
  Tile *t = tileFor(playIdx);
  if (!t) return;
  setProgress(t, 0);
  lv_obj_remove_flag(t->bar, LV_OBJ_FLAG_HIDDEN);
  if (t->eq) lv_obj_remove_flag(t->eq, LV_OBJ_FLAG_HIDDEN);
  String g = cfg::gifPath(cfg::buttons[playIdx]);
  if (!g.length()) return;
  uint32_t t0 = millis();
  playGif = lv_gif_create(t->obj);
  lv_gif_set_color_format(playGif, LV_COLOR_FORMAT_RGB565);
  lv_gif_set_src(playGif, g.c_str());
  lv_obj_remove_flag(playGif, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_center(playGif);  // the GIF has button size: covers the frame too (ADR-032)
  lv_obj_move_to_index(playGif, 1);  // above the static image, below bar/labels/equalizer
  lv_obj_add_flag(t->img, LV_OBJ_FLAG_HIDDEN);  // else the image is redrawn under every GIF frame
  if (radius && clipCorner) lv_obj_set_style_clip_corner(t->obj, true, 0);  // one tile only: affordable
  gifT0 = t0;
  gifWaitFrame = true;
  Serial.printf("[board] GIF %s opened in %u ms\n", g.c_str(), millis() - t0);
}

static void onRefrReady(lv_event_t *) {
  if (!gifWaitFrame) return;
  gifWaitFrame = false;
  Serial.printf("[board] first GIF frame on screen after %u ms\n", millis() - gifT0);
}

static void stopSound() {
  if (playIdx >= 0 && player::isActive(playSeq)) player::stop();
  stopVisual();
  playIdx = -1;
}

bool playing() { return playIdx >= 0 && player::isActive(playSeq); }

void applyVolume() {
  if (playing()) player::setVolume(playSeq, cfg::volumeFor(cfg::buttons[playIdx]));
}

static void tickCb(lv_timer_t *) {
  if (playIdx < 0) return;
  if (!player::isActive(playSeq)) {
    stopVisual();
    playIdx = -1;
    return;
  }
  if (Tile *t = tileFor(playIdx)) {
    setProgress(t, player::progress(playSeq));
    if (t->eq) {
      uint8_t lv[5];
      player::levels(lv);
      int hMax = lv_obj_get_height(t->eq);
      for (int i = 0; i < 5; i++) {
        int h = max(3, hMax * lv[i] / 100);
        lv_obj_t *b = lv_obj_get_child(t->eq, i);
        if (lv_obj_get_height(b) != h) lv_obj_set_height(b, h);
      }
    }
  }
}

void press(int idx) {
  if (idx < 0 || idx >= (int)cfg::buttons.size()) return;
  const cfg::Button &b = cfg::buttons[idx];
  if (!b.sound.length()) { Serial.printf("[board] %s: no sound file\n", b.id.c_str()); return; }
  bool active = playIdx == idx && player::isActive(playSeq);
  if (active && cfg::S.retrigger == cfg::Retrigger::Finish) return;
  stopVisual();
  if (active && cfg::S.retrigger == cfg::Retrigger::Stop) {
    player::stop();
    playIdx = -1;
    return;
  }
  playIdx = idx;
  player::Part parts[player::MAX_PARTS];
  int n = 0;
  auto addPart = [&](const cfg::Button &x) {
    if (n < player::MAX_PARTS && x.sound.length())
      parts[n++] = {x.sound.c_str(), cfg::volumeFor(x), x.rate, x.trimS, x.trimE};
  };
  addPart(b);
  for (auto &id : b.chain) { int ci = cfg::indexOf(id); if (ci >= 0) addPart(cfg::buttons[ci]); }
  playSeq = player::play(parts, n);
  stats::count(b.id);
  startVisual();
}

static void buildPage();

// theme pack decoration + image-colour border + arcade look (styles only, no image-cache impact)
static void applyDeco(lv_obj_t *o, int idx) {
  lv_obj_set_style_shadow_width(o, 0, 0);
  lv_obj_set_style_shadow_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_shadow_offset_x(o, 0, 0);
  lv_obj_set_style_shadow_offset_y(o, 0, 0);
  lv_obj_set_style_shadow_spread(o, 0, 0);
  int bw = theme::deco.border;
  lv_color_t bc = theme::deco.borderColor;
  if (cfg::S.imageBorder && idx >= 0) { bw = 4; bc = imgcache::color(idx); }
  if (cfg::S.shape == cfg::SHAPE_ARCADE) {  // accent ring + darker "3D" base below (mockup .sh-arcade)
    bw = 5;
    if (!cfg::S.imageBorder) bc = theme::ACCENT;
    lv_obj_set_style_shadow_color(o, lv_color_mix(theme::ACCENT, lv_color_black(), 115), 0);
    lv_obj_set_style_shadow_width(o, 1, 0);
    lv_obj_set_style_shadow_offset_y(o, 6, 0);
  } else if (theme::deco.shadowX || theme::deco.shadowY) {  // comic: hard offset shadow
    lv_obj_set_style_shadow_color(o, theme::deco.shadowColor, 0);
    lv_obj_set_style_shadow_width(o, 1, 0);
    lv_obj_set_style_shadow_offset_x(o, theme::deco.shadowX, 0);
    lv_obj_set_style_shadow_offset_y(o, theme::deco.shadowY, 0);
  } else if (theme::deco.glow) {  // arcade pack: accent glow
    lv_obj_set_style_shadow_color(o, theme::ACCENT, 0);
    lv_obj_set_style_shadow_width(o, theme::deco.glow * 2, 0);
    lv_obj_set_style_shadow_opa(o, LV_OPA_50, 0);
  }
  lv_obj_set_style_border_width(o, bw, 0);
  lv_obj_set_style_border_color(o, bc, 0);
  lv_obj_set_style_border_post(o, true, 0);  // border over the image
}

static void glowDone(lv_anim_t *a) {
  lv_obj_t *o = (lv_obj_t *)a->var;
  applyDeco(o, (int)(intptr_t)lv_obj_get_user_data(o));
}

// ---------- press effects (ADR-022), only with "Animationen" on ----------
static void animScale(void *o, int32_t v) { lv_obj_set_style_transform_scale((lv_obj_t *)o, v, 0); }
static void animRot(void *o, int32_t v) { lv_obj_set_style_transform_rotation((lv_obj_t *)o, v, 0); }
static void animShadow(void *o, int32_t v) { lv_obj_set_style_shadow_opa((lv_obj_t *)o, v, 0); }
static void animDone(lv_anim_t *a) {  // back to the resting state (transform layers cost RAM)
  lv_obj_t *o = (lv_obj_t *)a->var;
  lv_obj_set_style_transform_scale(o, LV_SCALE_NONE, 0);
  lv_obj_set_style_transform_rotation(o, 0, 0);
}
static void delObj(lv_anim_t *a) { lv_obj_delete((lv_obj_t *)a->var); }

static int32_t bouncePath(const lv_anim_t *a) {  // 1 -> 0.86 -> 1.08 -> 1 (mockup @keyframes bo)
  uint32_t p = (uint32_t)a->act_time * 1024 / max<uint32_t>(1, a->duration);
  int32_t v;
  if (p < 307) v = 1024 - (int32_t)p * 143 / 307;                    // to 0.86
  else if (p < 614) v = 881 + (int32_t)(p - 307) * 225 / 307;        // to 1.08
  else v = 1106 - (int32_t)(p - 614) * 82 / 410;                     // to 1
  return LV_SCALE_NONE * v / 1024;
}
static int32_t wobblePath(const lv_anim_t *a) {  // 0, -6°, 5°, -3°, 2°, 0 (mockup @keyframes wo)
  static const int16_t K[] = {0, -60, 50, -30, 20, 0};
  uint32_t p = (uint32_t)a->act_time * 500 / max<uint32_t>(1, a->duration);  // 0..500
  int i = min<int>(p / 100, 4);
  int f = p - i * 100;
  return K[i] + (K[i + 1] - K[i]) * f / 100;
}

static void pivotCenter(lv_obj_t *o) {
  lv_obj_set_style_transform_pivot_x(o, tileW / 2, 0);
  lv_obj_set_style_transform_pivot_y(o, tileH / 2, 0);
}

static void wobble(lv_obj_t *o) {
  pivotCenter(o);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, o);
  lv_anim_set_exec_cb(&a, animRot);
  lv_anim_set_values(&a, 0, 0);
  lv_anim_set_duration(&a, 500);
  lv_anim_set_path_cb(&a, wobblePath);
  lv_anim_set_completed_cb(&a, animDone);
  lv_anim_start(&a);
}

static void confetti(int cx, int cy) {
  static const uint32_t C[] = {0xf5c400, 0xff3b30, 0x3fb6ff, 0x22d3a6, 0xff2bd6, 0x8b5cf6};
  for (int i = 0; i < 14; i++) {
    lv_obj_t *c = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, 8, 12);
    lv_obj_set_style_radius(c, 2, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(C[i % 6]), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(c, cx, cy);
    int dx = (int)(esp_random() % 160) - 80, dy = -(int)(esp_random() % 110) - 30;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, c);
    lv_anim_set_duration(&a, 700 + esp_random() % 300);
    lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_x);
    lv_anim_set_values(&a, cx, cx + dx);
    lv_anim_start(&a);
    lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_y);
    lv_anim_set_values(&a, cy, cy + dy + 220);  // up, then falling (ease-in path ≈ gravity)
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
    lv_anim_set_completed_cb(&a, delObj);
    lv_anim_start(&a);
  }
}

static void onTileClicked(lv_event_t *e) {
  int idx = (int)(intptr_t)lv_event_get_user_data(e);
  if (curMode == Mode::Play) {
    press(idx);
    lv_obj_t *o = lv_event_get_current_target_obj(e);
    if (o && cfg::S.anim) {
      lv_anim_delete(o, nullptr);
      lv_obj_set_style_transform_scale(o, LV_SCALE_NONE, 0);
      lv_obj_set_style_transform_rotation(o, 0, 0);
      lv_anim_t a;
      lv_anim_init(&a);
      lv_anim_set_var(&a, o);
      lv_anim_set_completed_cb(&a, animDone);
      switch (cfg::S.pressFx) {
        case cfg::FX_GLOW:  // accent halo fading out
          lv_obj_set_style_shadow_color(o, theme::ACCENT, 0);
          lv_obj_set_style_shadow_width(o, 28, 0);
          lv_obj_set_style_shadow_spread(o, 2, 0);
          lv_obj_set_style_shadow_offset_x(o, 0, 0);
          lv_obj_set_style_shadow_offset_y(o, 0, 0);
          lv_anim_set_exec_cb(&a, animShadow);
          lv_anim_set_values(&a, LV_OPA_COVER, 0);
          lv_anim_set_duration(&a, 450);
          lv_anim_set_completed_cb(&a, glowDone);
          lv_anim_start(&a);
          break;
        case cfg::FX_PRESS:  // pressed in, then back
          pivotCenter(o);
          lv_anim_set_exec_cb(&a, animScale);
          lv_anim_set_values(&a, LV_SCALE_NONE * 9 / 10, LV_SCALE_NONE);
          lv_anim_set_duration(&a, 170);
          lv_anim_start(&a);
          break;
        case cfg::FX_BOUNCE:
          pivotCenter(o);
          lv_anim_set_exec_cb(&a, animScale);
          lv_anim_set_values(&a, 0, 0);
          lv_anim_set_path_cb(&a, bouncePath);
          lv_anim_set_duration(&a, 400);
          lv_anim_start(&a);
          break;
        case cfg::FX_WOBBLE: wobble(o); break;
        case cfg::FX_RIPPLE: {  // accent circle growing from the touch point
          int x, y;
          hw::touchPoint(x, y);
          lv_area_t c;
          lv_obj_get_coords(o, &c);
          lv_obj_t *r = lv_obj_create(o);
          lv_obj_remove_style_all(r);
          lv_obj_set_style_radius(r, LV_RADIUS_CIRCLE, 0);
          lv_obj_set_style_bg_color(r, theme::ACCENT, 0);
          lv_obj_set_style_bg_opa(r, LV_OPA_60, 0);
          lv_obj_remove_flag(r, LV_OBJ_FLAG_CLICKABLE);
          lv_obj_add_flag(r, LV_OBJ_FLAG_FLOATING);
          lv_obj_set_user_data(r, (void *)(intptr_t)((x - c.x1) << 16 | (y - c.y1)));
          lv_anim_set_var(&a, r);
          lv_anim_set_exec_cb(&a, [](void *v, int32_t d) {
            lv_obj_t *r = (lv_obj_t *)v;
            intptr_t p = (intptr_t)lv_obj_get_user_data(r);
            lv_obj_set_size(r, d, d);
            lv_obj_set_pos(r, (int)(p >> 16) - d / 2, (int)(p & 0xffff) - d / 2);
            lv_obj_set_style_bg_opa(r, LV_OPA_60 * (2 * tileW - d) / (2 * tileW), 0);
          });
          lv_anim_set_values(&a, 20, 2 * tileW);
          lv_anim_set_duration(&a, 550);
          lv_anim_set_completed_cb(&a, delObj);
          lv_anim_start(&a);
          break;
        }
        case cfg::FX_CONFETTI: {
          lv_area_t c;
          lv_obj_get_coords(o, &c);
          confetti((c.x1 + c.x2) / 2, (c.y1 + c.y2) / 2);
          break;
        }
      }
    }
  }
  else if (curMode == Mode::Edit) editor::open(idx);
}

// idle gags (ADR-022): now and then a random button of the page wobbles
static void gagTick(lv_timer_t *t) {
  lv_timer_set_period(t, 9000 + esp_random() % 12000);
  if (!cfg::S.idleGags || !cfg::S.anim || curMode != Mode::Play || playing() || hw::sleeping() || tiles.empty()) return;
  if (lv_screen_active() != scr || lv_display_get_inactive_time(nullptr) < 15000) return;
  wobble(tiles[esp_random() % tiles.size()].obj);
}

// ---------- sort mode (ADR-007/008/032): hold, drag, drop = insert and shift ----------
static void onTileLongPressed(lv_event_t *e) {
  if (curMode != Mode::Sort || dragging) return;
  int idx = (int)(intptr_t)lv_event_get_user_data(e);
  dragging = true;
  dragFrom = idx;
  dragTarget = idx;
  order.clear();
  for (int i = 0; i < (int)cfg::buttons.size(); i++) order.push_back(i);
  ghost = lv_image_create(lv_layer_top());
  if (const void *src = imgcache::get(idx)) lv_image_set_src(ghost, src);
  else {
    lv_obj_set_size(ghost, tileW, tileH);
    lv_obj_set_style_bg_color(ghost, theme::TILE, 0);
    lv_obj_set_style_bg_opa(ghost, LV_OPA_COVER, 0);
  }
  lv_obj_set_style_outline_color(ghost, theme::ACCENT, 0);
  lv_obj_set_style_outline_width(ghost, 4, 0);
  lv_obj_set_style_radius(ghost, imgRadius, 0);
  lv_obj_remove_flag(ghost, LV_OBJ_FLAG_CLICKABLE);
  int x, y;
  hw::touchPoint(x, y);
  lv_obj_set_pos(ghost, x - imgW / 2, y - imgH / 2);
  edgeSince = 0;
  dragStartPending = true;  // re-layout outside this event (it deletes the pressed tile)
  Serial.printf("[sort] drag %s from %d\n", cfg::buttons[idx].id.c_str(), idx);
}

static void setTarget(int target) {
  if (target == dragTarget) return;
  dragTarget = target;
  order.clear();
  for (int i = 0; i < (int)cfg::buttons.size(); i++) if (i != dragFrom) order.push_back(i);
  order.insert(order.begin() + target, dragFrom);
  buildPage();
}

static void dragTick(lv_timer_t *) {
  if (!dragging) return;
  if (dragStartPending) { dragStartPending = false; buildPage(); }
  int x, y;
  bool down = hw::touchPoint(x, y);
  if (down) {
    lv_obj_set_pos(ghost, x - imgW / 2, y - imgH / 2);
    bool left = x < EDGE && curPage > 0, right = x > LCD_W - EDGE && curPage + 1 < pages();
    if (left || right) {  // hold at the edge = flip page while dragging
      if (!edgeSince) edgeSince = millis();
      else if (millis() - edgeSince > 700) {
        curPage += right ? 1 : -1;
        edgeSince = 0;
        Serial.printf("[sort] page %d\n", curPage + 1);
        // drop position follows to the new page: first slot (moving right) or last slot (moving left)
        int t = right ? curPage * perPage() : curPage * perPage() + perPage() - 1;
        int n = cfg::buttons.size();
        t = min(t, n - 1);
        if (t == dragTarget) buildPage(); else setTarget(t);
      }
      return;
    }
    edgeSince = 0;
    int c = constrain((x - offX) / (tileW + GRID_GAP), 0, cfg::S.cols - 1);
    int r = constrain((y - offY) / (tileH + GRID_GAP), 0, cfg::S.rows - 1);
    int slot = min(r * cfg::S.cols + c, perPage() - 1);
    setTarget(min(curPage * perPage() + slot, (int)cfg::buttons.size() - 1));
    return;
  }
  // released: commit
  dragging = false;
  lv_obj_delete(ghost);
  ghost = nullptr;
  order.clear();
  if (dragTarget != dragFrom) {
    cfg::move(dragFrom, dragTarget);
    imgcache::move(dragFrom, dragTarget);
    sortDirty = true;
  }
  Serial.printf("[sort] drop %d -> %d\n", dragFrom, dragTarget);
  buildPage();
}

// ---------- page ----------
static void onGesture(lv_event_t *) {
  if (dragging) return;
  lv_dir_t d = lv_indev_get_gesture_dir(lv_indev_active());
  if (d == LV_DIR_LEFT && curPage + 1 < pages()) gotoPage(curPage + 1);
  else if (d == LV_DIR_RIGHT && curPage > 0) gotoPage(curPage - 1);
}

static void onGearClicked(lv_event_t *) {
  if (curMode == Mode::Play) settings::show();
}

static void onDone(lv_event_t *) {
  Mode m = curMode;
  if (sortDirty) { cfg::save(); sortDirty = false; }
  setMode(Mode::Play);
  Serial.printf("[board] %s done\n", m == Mode::Sort ? "sort" : "edit");
  settings::show(m == Mode::Sort ? settings::SEC_SORT : settings::SEC_EDIT);
}

static void onPageBtn(lv_event_t *e) { gotoPage(curPage + (int)(intptr_t)lv_event_get_user_data(e)); }

static lv_obj_t *makeCell(int slot) {
  int c = slot % cfg::S.cols, r = slot / cfg::S.cols;
  lv_obj_t *o = lv_obj_create(scr);
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, tileW, tileH);
  lv_obj_set_pos(o, offX + c * (tileW + GRID_GAP), offY + r * (tileH + GRID_GAP));
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(o, LV_OBJ_FLAG_GESTURE_BUBBLE);
  // press feedback: accent outline (cheap, drawn in the gap)
  lv_obj_set_style_outline_color(o, theme::ACCENT, LV_STATE_PRESSED);
  lv_obj_set_style_outline_width(o, 3, LV_STATE_PRESSED);
  lv_obj_set_style_outline_pad(o, 1, LV_STATE_PRESSED);
  if (cfg::S.shape == cfg::SHAPE_ARCADE) lv_obj_set_style_translate_y(o, 4, LV_STATE_PRESSED);  // arcade key goes down
  return o;
}

static lv_obj_t *text(lv_obj_t *parent, const char *s, const lv_font_t *f, lv_color_t c) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, s);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, c, 0);
  return l;
}

static void buildTile(int slot, int idx, bool placeholder) {
  const cfg::Button &b = cfg::buttons[idx];
  Tile t{makeCell(slot), nullptr, nullptr, nullptr, idx};
  lv_obj_set_user_data(t.obj, (void *)(intptr_t)idx);
  const void *src = imgcache::get(idx);
  bool circle = circleShape();
  if (cfg::S.frame || !src || circle) {
    lv_obj_set_style_bg_color(t.obj, theme::TILE, 0);
    lv_obj_set_style_bg_opa(t.obj, LV_OPA_COVER, 0);
  }
  t.img = lv_image_create(t.obj);
  if (src) lv_image_set_src(t.img, src);
  else lv_obj_set_size(t.img, 1, 1);
  lv_obj_align(t.img, LV_ALIGN_TOP_MID, 0, imgY);
  if (cfg::S.labels || !src) {
    lv_obj_t *l = text(t.obj, b.label.c_str(), hw::fontSmall, theme::TEXT);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(l, tileW - 8, lv_font_get_line_height(hw::fontSmall));  // one line, "…" when too long
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    if (!src) lv_obj_align(l, LV_ALIGN_CENTER, 0, 0);
    else if (circle) {  // pill over the lower part of the round image
      lv_obj_set_width(l, tileW * 64 / 100);
      lv_obj_set_style_text_color(l, lv_color_white(), 0);
      lv_obj_set_style_bg_color(l, lv_color_black(), 0);
      lv_obj_set_style_bg_opa(l, LV_OPA_70, 0);
      lv_obj_set_style_radius(l, LV_RADIUS_CIRCLE, 0);
      lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -tileH / 10);
    }
    else if (cfg::S.frame) lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -3);
    else {  // overlaid on the image
      lv_obj_set_style_text_color(l, lv_color_white(), 0);
      lv_obj_set_style_bg_color(l, lv_color_black(), 0);
      lv_obj_set_style_bg_opa(l, LV_OPA_50, 0);
      lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -8);
    }
  }
  if (!b.sound.length()) {  // missing sound file
    lv_obj_t *w = text(t.obj, LV_SYMBOL_WARNING, &lv_font_montserrat_24, theme::ACCENT);
    lv_obj_align(w, LV_ALIGN_TOP_RIGHT, -6, 6);
  }
  if (curMode == Mode::Edit) {
    lv_obj_t *e = text(t.obj, LV_SYMBOL_EDIT, &lv_font_montserrat_20, theme::ON_ACCENT);
    lv_obj_set_style_bg_color(e, theme::ACCENT, 0);
    lv_obj_set_style_bg_opa(e, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(e, 6, 0);
    lv_obj_set_style_radius(e, 6, 0);
    lv_obj_align(e, LV_ALIGN_TOP_LEFT, 4, 4);
  }
  if (placeholder) {  // drop position of the dragged button
    lv_obj_set_style_opa(t.img, LV_OPA_30, 0);
    lv_obj_set_style_border_color(t.obj, theme::ACCENT, 0);
    lv_obj_set_style_border_width(t.obj, 3, 0);
  }
  if (cfg::S.eq) {  // equalizer bars over the lower image area while playing (mockup .eq)
    t.eq = lv_obj_create(t.obj);
    lv_obj_remove_style_all(t.eq);
    lv_obj_set_size(t.eq, tileW * 60 / 100, tileH * 30 / 100);
    lv_obj_align(t.eq, LV_ALIGN_BOTTOM_MID, 0, -tileH * 24 / 100);
    lv_obj_set_flex_flow(t.eq, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(t.eq, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_remove_flag(t.eq, LV_OBJ_FLAG_CLICKABLE);
    for (int i = 0; i < 5; i++) {
      lv_obj_t *b = lv_obj_create(t.eq);
      lv_obj_remove_style_all(b);
      lv_obj_set_size(b, tileW * 60 / 100 / 7, 3);
      lv_obj_set_style_bg_color(b, theme::ACCENT, 0);
      lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
      lv_obj_set_style_border_color(b, lv_color_black(), 0);
      lv_obj_set_style_border_width(b, 1, 0);
      lv_obj_set_style_border_opa(b, LV_OPA_50, 0);
      lv_obj_set_style_radius(b, 2, 0);
    }
    lv_obj_add_flag(t.eq, LV_OBJ_FLAG_HIDDEN);
  }
  t.bar = lv_obj_create(t.obj);
  lv_obj_remove_style_all(t.bar);
  lv_obj_remove_flag(t.bar, LV_OBJ_FLAG_CLICKABLE);
  if (!cfg::S.ring) {
    lv_obj_set_size(t.bar, 0, 6);
    lv_obj_set_style_bg_color(t.bar, theme::ACCENT, 0);
    lv_obj_set_style_bg_opa(t.bar, LV_OPA_COVER, 0);
    lv_obj_align(t.bar, circle ? LV_ALIGN_BOTTOM_MID : LV_ALIGN_BOTTOM_LEFT, 0, circle ? -tileH / 30 : 0);
    if (circle) lv_obj_set_style_radius(t.bar, 3, 0);
  } else if (circle) {
    lv_obj_set_size(t.bar, tileW, tileH);
    lv_obj_t *arc = lv_arc_create(t.bar);
    lv_obj_remove_style_all(arc);
    int d = min(tileW, tileH);
    lv_obj_set_size(arc, d, d);
    lv_obj_center(arc);
    lv_arc_set_range(arc, 0, 1000);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_rotation(arc, 270);
    lv_arc_set_value(arc, 0);
    lv_obj_set_style_arc_width(arc, RING_W + 1, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, theme::ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, false, LV_PART_INDICATOR);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  } else {
    lv_obj_set_size(t.bar, tileW, tileH);
    for (int i = 0; i < 4; i++) {  // top, right, bottom, left edge
      lv_obj_t *e = lv_obj_create(t.bar);
      lv_obj_remove_style_all(e);
      lv_obj_set_style_bg_color(e, theme::ACCENT, 0);
      lv_obj_set_style_bg_opa(e, LV_OPA_COVER, 0);
      bool hor = i % 2 == 0;
      lv_obj_set_size(e, hor ? 0 : RING_W, hor ? RING_W : 0);
      lv_obj_set_pos(e, i == 1 ? tileW - RING_W : 0, i == 2 ? tileH - RING_W : 0);
    }
  }
  lv_obj_add_flag(t.bar, LV_OBJ_FLAG_HIDDEN);
  if (!placeholder) applyDeco(t.obj, idx);
  lv_obj_add_event_cb(t.obj, onTileClicked, LV_EVENT_CLICKED, (void *)(intptr_t)idx);
  lv_obj_add_event_cb(t.obj, onTileLongPressed, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)idx);
  tiles.push_back(t);
}

static lv_obj_t *flatButton(lv_obj_t *parent, const char *s, lv_event_cb_t cb, void *ud) {
  lv_obj_t *b = lv_button_create(parent);
  lv_obj_set_style_bg_color(b, theme::ON_ACCENT, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_20, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_40, LV_STATE_PRESSED);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 6, 0);
  lv_obj_t *l = text(b, s, hw::fontSmall, theme::ON_ACCENT);
  lv_obj_center(l);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
  return b;
}

static void buildGear() {
  lv_obj_t *g = makeCell(cfg::S.cols * cfg::S.rows - 1);
  char pg[16];
  snprintf(pg, sizeof pg, "%d / %d", curPage + 1, pages());
  if (curMode == Mode::Play) {
    lv_obj_set_style_bg_color(g, theme::TILE, 0);
    lv_obj_set_style_bg_opa(g, LV_OPA_COVER, 0);
    String pn = cfg::pageName(curPage);
    lv_obj_t *gi = text(g, LV_SYMBOL_SETTINGS, tileH >= 140 ? &lv_font_montserrat_48 : &lv_font_montserrat_32, theme::DIM);
    lv_obj_align(gi, LV_ALIGN_CENTER, 0, pn.length() ? -2 : -10);
    if (pn.length()) {  // page name (ADR-014)
      lv_obj_t *nl = text(g, pn.c_str(), hw::fontSmall, theme::TEXT);
      lv_label_set_long_mode(nl, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_size(nl, tileW - 10, lv_font_get_line_height(hw::fontSmall));
      lv_obj_set_style_text_align(nl, LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_align(nl, LV_ALIGN_TOP_MID, 0, 8);
    }
    lv_obj_t *pl = text(g, pg, hw::fontSmall, theme::DIM);
    lv_obj_align(pl, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_add_event_cb(g, onGearClicked, LV_EVENT_CLICKED, nullptr);
    return;
  }
  // edit/sort: accent cell with the mode name, page and "Fertig"
  lv_obj_set_style_bg_color(g, theme::ACCENT, 0);
  lv_obj_set_style_bg_opa(g, LV_OPA_COVER, 0);
  lv_obj_remove_flag(g, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t *m = text(g, tr(curMode == Mode::Sort ? T_SORT_MODE : T_EDIT_MODE), hw::fontSmall, theme::ON_ACCENT);
  lv_label_set_long_mode(m, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(m, tileW - 10);
  lv_obj_set_style_text_align(m, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(m, LV_ALIGN_TOP_MID, 0, 6);
  lv_obj_t *pl = text(g, pg, hw::fontSmall, theme::ON_ACCENT);
  lv_obj_align(pl, LV_ALIGN_CENTER, 0, -6);
  if (curMode == Mode::Sort) {  // page arrows (swipe also works when not dragging)
    lv_obj_t *p = flatButton(g, LV_SYMBOL_LEFT, onPageBtn, (void *)(intptr_t)-1);
    lv_obj_align(p, LV_ALIGN_LEFT_MID, 4, -6);
    lv_obj_t *n = flatButton(g, LV_SYMBOL_RIGHT, onPageBtn, (void *)(intptr_t)1);
    lv_obj_align(n, LV_ALIGN_RIGHT_MID, -4, -6);
  }
  char done[32];
  snprintf(done, sizeof done, LV_SYMBOL_OK " %s", tr(T_DONE));
  lv_obj_t *d = flatButton(g, done, onDone, nullptr);
  lv_obj_align(d, LV_ALIGN_BOTTOM_MID, 0, -6);
}

static void buildPage() {
  uint32_t t0 = millis();
  if (playGif) playGif = nullptr;  // deleted with the page
  lv_obj_clean(scr);
  if (curMode == Mode::Play) lv_obj_set_style_bg_color(scr, theme::pageBg(curPage), 0);
  tiles.clear();
  int n = cfg::buttons.size();
  for (int s = 0; s < perPage(); s++) {
    int pos = curPage * perPage() + s;
    if (pos >= n) break;
    int idx = idxAt(pos);
    buildTile(s, idx, dragging && idx == dragFrom);
  }
  buildGear();
  if (curMode == Mode::Play && playIdx >= 0 && player::isActive(playSeq)) startVisual();  // its button is on this page
  Serial.printf("[board] page %d/%d built in %u ms\n", curPage + 1, pages(), millis() - t0);
}

void gotoPage(int p) {
  if (p < 0 || p >= pages()) return;
  curPage = p;
  buildPage();
}

static void styleScreen() {
  lv_obj_set_style_bg_color(scr, theme::pageBg(curPage), 0);
  bool hz = curMode != Mode::Play;  // hazard look of the edit/sort modes, visible in the gaps (ADR-032)
  const void *bg = hz ? theme::hazard() : theme::pattern();
  lv_obj_set_style_bg_image_src(scr, bg, 0);
  lv_obj_set_style_bg_image_tiled(scr, bg != nullptr, 0);
}

void setMode(Mode m) {
  if (m == curMode) return;
  stopSound();
  curMode = m;
  Serial.printf("[board] mode %s\n", m == Mode::Play ? "play" : m == Mode::Edit ? "edit" : "sort");
  styleScreen();
  buildPage();
}

static lv_obj_t *loadBar = nullptr;
static void loadProgress(int done, int total) {
  lv_bar_set_value(loadBar, done * 100 / max(1, total), LV_ANIM_OFF);
  lv_refr_now(nullptr);
}

static void buildCache(bool keepScreen) {
  lv_obj_t *prev = lv_screen_active();  // settings may be open while the web UI changes things
  lv_obj_t *ls = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(ls, theme::BG, 0);
  lv_obj_t *l = text(ls, tr(T_LOADING), hw::fontMid, theme::TEXT);
  lv_obj_align(l, LV_ALIGN_CENTER, 0, -30);
  loadBar = lv_bar_create(ls);
  lv_obj_set_size(loadBar, 400, 12);
  lv_obj_align(loadBar, LV_ALIGN_CENTER, 0, 20);
  lv_obj_set_style_bg_color(loadBar, theme::ACCENT, LV_PART_INDICATOR);
  lv_screen_load(ls);
  lv_refr_now(nullptr);
  imgcache::build(imgW, imgH, imgRadius, cfg::S.cover, imgBg, loadProgress);
  lv_screen_load(keepScreen && prev ? prev : scr);
  lv_obj_delete(ls);
}

// waking touch on a sound button of the board in play mode: let it play (ADR-040)
static bool wakeOnTile(int x, int y) {
  if (lv_screen_active() != scr || curMode != Mode::Play) return false;
  for (auto &t : tiles) {
    lv_area_t a;
    lv_obj_get_coords(t.obj, &a);
    if (x >= a.x1 && x <= a.x2 && y >= a.y1 && y <= a.y2) return true;
  }
  return false;
}

void begin() {
  hw::setWakePassThrough(wakeOnTile);
  computeLayout();
  scr = lv_obj_create(nullptr);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(scr, onGesture, LV_EVENT_GESTURE, nullptr);
  lv_display_add_event_cb(lv_display_get_default(), onRefrReady, LV_EVENT_REFR_READY, nullptr);
  styleScreen();
  buildCache(false);
  buildPage();
  lv_timer_create(tickCb, 50, nullptr);
  lv_timer_create(dragTick, 30, nullptr);
  lv_timer_create(gagTick, 12000, nullptr);
}

void show() { lv_screen_load(scr); }

void rebuild() {
  stopSound();
  computeLayout();
  styleScreen();
  curPage = min(curPage, pages() - 1);
  buildCache(lv_screen_active() != scr);
  buildPage();
}

void stopAll() { stopSound(); }

void playExternal(int idx) {  // "play on the device" from the web UI: sound + visuals if the button is on this page
  press(idx);
}

void refresh() {
  if (dragging) return;  // the web UI changed something mid-drag: the drop rebuilds anyway
  curPage = min(curPage, pages() - 1);
  styleScreen();
  buildPage();
}

void resetOrderById() {
  int n = cfg::buttons.size();
  for (int i = 0; i < n; i++) {  // selection sort with paired moves, keeps the image cache in step
    int m = i;
    for (int j = i + 1; j < n; j++) if (cfg::buttons[j].id < cfg::buttons[m].id) m = j;
    if (m != i) { cfg::move(m, i); imgcache::move(m, i); }
  }
  cfg::save();
  refresh();
}

// ---------- new sound files (ADR-014) ----------
static void addNewAsync(void *) {
  cfg::addNewSounds();
  cfg::save();
  rebuild();
}

static void onNewAnswer(lv_event_t *e) {
  bool add = (bool)(intptr_t)lv_event_get_user_data(e);
  lv_obj_t *mb = (lv_obj_t *)lv_obj_get_user_data(lv_event_get_current_target_obj(e));
  lv_msgbox_close(mb);
  Serial.printf("[board] new sounds: %s\n", add ? "add" : "later");
  if (add) lv_async_call(addNewAsync, nullptr);
}

void offerNewSounds() {
  if (cfg::newSounds.empty()) return;
  lv_obj_t *mb = lv_msgbox_create(nullptr);
  lv_msgbox_add_title(mb, tr(T_NEW_TITLE));
  char buf[96];
  snprintf(buf, sizeof buf, tr(T_NEW_TEXT), (int)cfg::newSounds.size());
  lv_msgbox_add_text(mb, buf);
  lv_obj_t *later = lv_msgbox_add_footer_button(mb, tr(T_LATER));
  lv_obj_t *add = lv_msgbox_add_footer_button(mb, tr(T_ADD));
  for (lv_obj_t *b : {later, add}) lv_obj_set_user_data(b, mb);
  lv_obj_add_event_cb(later, onNewAnswer, LV_EVENT_CLICKED, (void *)0);
  lv_obj_add_event_cb(add, onNewAnswer, LV_EVENT_CLICKED, (void *)1);
  lv_obj_set_width(mb, 520);
  Serial.printf("[board] offering %d new sound(s)\n", (int)cfg::newSounds.size());
}

}  // namespace board
