#include "ui_settings.h"
#include "ui_board.h"
#include "board_config.h"
#include "app_config.h"
#include "audio_player.h"
#include "theme.h"
#include "i18n.h"
#include "hw.h"
#include "stats.h"
#include "web.h"
#include "image_cache.h"
#include <SD.h>
#include <vector>

namespace settings {

static lv_obj_t *scr = nullptr, *pane = nullptr;
static lv_obj_t *nav[SEC_COUNT];
static int curSec = SEC_GENERAL;
static bool cacheDirty = false, pageDirty = false, cfgDirty = false;
static std::vector<std::vector<const char *>> maps;  // button matrix maps must outlive their widgets

static const int SIDE_W = 220;
static const uint8_t SAVER_MIN[] = {0, 5, 10, 30};
static const uint8_t GRIDS[][2] = {{3, 2}, {4, 3}, {5, 3}, {6, 4}};

enum Key { K_BRIGHT, K_VOL, K_DESIGN, K_LANG, K_SAVER, K_RETRIG, K_FADE, K_GRID, K_FIT, K_LABELS, K_FRAME, K_SHAPE, K_ANIM, K_GIF, K_ACCENT,
           K_PAGECOL, K_IMGBORDER, K_PRESSFX, K_PROGRESS, K_EQ, K_IDLE, K_AP, K_APOFF, K_FLIP };
static const uint8_t APOFF_MIN[] = {5, 10, 30};
static lv_obj_t *apStatus = nullptr;
static std::vector<String> packKeys;

static void buildPane();
static void build();

bool isShown() { return scr != nullptr; }

// ---------- widgets ----------
static lv_obj_t *text(lv_obj_t *p, const char *s, const lv_font_t *f, lv_color_t c) {
  lv_obj_t *l = lv_label_create(p);
  lv_label_set_text(l, s);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, c, 0);
  return l;
}

// one settings row: title (+ optional hint) on the left, control container on the right
static lv_obj_t *row(const char *title, const char *hint, bool column = false) {
  lv_obj_t *r = lv_obj_create(pane);
  lv_obj_remove_style_all(r);
  lv_obj_set_size(r, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_ver(r, 10, 0);
  lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_width(r, 1, 0);
  lv_obj_set_style_border_color(r, theme::LINE, 0);
  lv_obj_set_flex_flow(r, column ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, column ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(r, 8, 0);
  lv_obj_remove_flag(r, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *l = lv_obj_create(r);
  lv_obj_remove_style_all(l);
  lv_obj_set_size(l, column ? lv_pct(100) : 0, LV_SIZE_CONTENT);  // row: width from flex grow, so hints wrap
  lv_obj_set_flex_grow(l, column ? 0 : 1);
  lv_obj_set_style_pad_right(l, column ? 0 : 12, 0);
  lv_obj_set_flex_flow(l, LV_FLEX_FLOW_COLUMN);
  text(l, title, hw::fontMid, theme::TEXT);
  if (hint && *hint) {
    lv_obj_t *h = text(l, hint, hw::fontSmall, theme::DIM);
    lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(h, lv_pct(100));
  }
  return r;
}

static void heading(const char *s) {
  lv_obj_t *h = text(pane, s, hw::fontBig, theme::TEXT);
  lv_obj_set_style_pad_bottom(h, 6, 0);
}

static void note(const char *s) {
  lv_obj_t *n = text(pane, s, hw::fontSmall, theme::DIM);
  lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(n, lv_pct(100));
  lv_obj_set_style_pad_top(n, 10, 0);
}

static void onChange(lv_event_t *e);

static lv_obj_t *seg(lv_obj_t *r, Key k, std::initializer_list<const char *> opts, int sel) {
  int n = opts.size(), perRow = n > 4 ? (n + 1) / 2 : n;  // more than 4 options: two rows
  maps.emplace_back();
  int i = 0;
  for (const char *o : opts) {
    if (i && i % perRow == 0) maps.back().push_back("\n");
    maps.back().push_back(o);
    i++;
  }
  maps.back().push_back("");
  lv_obj_t *m = lv_buttonmatrix_create(r);
  lv_buttonmatrix_set_map(m, maps.back().data());
  lv_buttonmatrix_set_button_ctrl_all(m, LV_BUTTONMATRIX_CTRL_CHECKABLE);
  lv_buttonmatrix_set_one_checked(m, true);
  lv_buttonmatrix_set_button_ctrl(m, sel, LV_BUTTONMATRIX_CTRL_CHECKED);
  lv_obj_set_size(m, (perRow <= 2 ? 130 : 108) * perRow, n > 4 ? 96 : 52);
  lv_obj_set_style_text_font(m, hw::fontSmall, 0);
  lv_obj_set_style_pad_all(m, 4, 0);
  lv_obj_set_style_pad_gap(m, 4, 0);
  lv_obj_set_style_bg_color(m, theme::TILE, 0);
  lv_obj_set_style_border_width(m, 0, 0);
  lv_obj_set_style_bg_color(m, theme::PANEL, LV_PART_ITEMS);
  lv_obj_set_style_text_color(m, theme::TEXT, LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(m, 0, LV_PART_ITEMS);
  lv_obj_set_style_bg_color(m, theme::ACCENT, LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_set_style_text_color(m, theme::ON_ACCENT, LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_add_event_cb(m, onChange, LV_EVENT_VALUE_CHANGED, (void *)(intptr_t)k);
  return m;
}

static lv_obj_t *toggle(lv_obj_t *r, Key k, bool on) {
  lv_obj_t *s = lv_switch_create(r);
  lv_obj_set_size(s, 64, 34);
  if (on) lv_obj_add_state(s, LV_STATE_CHECKED);
  lv_obj_set_style_bg_color(s, theme::LINE, 0);
  lv_obj_set_style_bg_color(s, theme::ACCENT, LV_PART_INDICATOR | LV_STATE_CHECKED);
  lv_obj_add_event_cb(s, onChange, LV_EVENT_VALUE_CHANGED, (void *)(intptr_t)k);
  return s;
}

static lv_obj_t *slider(Key k, const char *title, int lo, int hi, int v) {
  lv_obj_t *r = row(title, nullptr);
  lv_obj_t *val = text(r, "", hw::fontMid, theme::DIM);
  lv_label_set_text_fmt(val, "%d %%", v);
  lv_obj_t *s = lv_slider_create(pane);
  lv_slider_set_range(s, lo, hi);
  lv_slider_set_value(s, v, LV_ANIM_OFF);
  lv_obj_set_width(s, lv_pct(94));
  lv_obj_set_style_margin_top(s, 14, 0);
  lv_obj_set_style_margin_bottom(s, 18, 0);
  lv_obj_set_style_margin_left(s, 12, 0);
  lv_obj_set_style_bg_color(s, theme::LINE, 0);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(s, theme::ACCENT, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(s, theme::ACCENT, LV_PART_KNOB);
  lv_obj_set_user_data(s, val);
  lv_obj_add_event_cb(s, onChange, LV_EVENT_VALUE_CHANGED, (void *)(intptr_t)k);
  return s;
}

static void onAccent(lv_event_t *e);
static void onOpenMode(lv_event_t *e);
static void onShrink(lv_event_t *e);
static void onPack(lv_event_t *e);
static void onApPass(lv_event_t *e);
static void onApStop(lv_event_t *e);
static void onStatsReset(lv_event_t *e);
static void onBackup(lv_event_t *e);
static void onRestore(lv_event_t *e);
static void onFactory(lv_event_t *e);

static lv_obj_t *actionButton(lv_obj_t *r, const char *s, lv_event_cb_t cb, void *ud) {
  lv_obj_t *b = lv_button_create(r);
  lv_obj_set_style_bg_color(b, theme::ACCENT, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_hor(b, 18, 0);
  lv_obj_set_style_pad_ver(b, 10, 0);
  lv_obj_t *l = text(b, s, hw::fontMid, theme::ON_ACCENT);
  lv_obj_center(l);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
  return b;
}

static lv_obj_t *info(const char *k, const String &v) {
  lv_obj_t *r = row(k, nullptr);
  return text(r, v.c_str(), hw::fontMid, theme::DIM);
}

// confirmation dialog: cb runs on "OK"
static void (*confirmCb)() = nullptr;
static void onConfirm(lv_event_t *e) {
  bool yes = (bool)(intptr_t)lv_event_get_user_data(e);
  lv_obj_t *mb = (lv_obj_t *)lv_obj_get_user_data(lv_event_get_current_target_obj(e));
  lv_msgbox_close(mb);
  if (yes && confirmCb) lv_async_call([](void *) { confirmCb(); }, nullptr);
}
static void confirm(const char *title, const char *msg, const char *okText, void (*cb)()) {
  confirmCb = cb;
  lv_obj_t *mb = lv_msgbox_create(nullptr);
  lv_msgbox_add_title(mb, title);
  lv_msgbox_add_text(mb, msg);
  lv_obj_t *no = lv_msgbox_add_footer_button(mb, tr(T_CANCEL));
  lv_obj_t *yes = lv_msgbox_add_footer_button(mb, okText);
  lv_obj_set_height(lv_msgbox_get_footer(mb), 76);  // finger-sized buttons (theme default is ~40 px)
  for (lv_obj_t *b : {no, yes}) {
    lv_obj_set_user_data(b, mb);
    lv_obj_set_height(b, 52);
    lv_obj_set_style_radius(b, 10, 0);
  }
  lv_obj_set_style_bg_color(no, theme::TILE, 0);
  lv_obj_set_style_text_color(no, theme::TEXT, 0);
  lv_obj_add_event_cb(no, onConfirm, LV_EVENT_CLICKED, (void *)0);
  lv_obj_add_event_cb(yes, onConfirm, LV_EVENT_CLICKED, (void *)1);
  lv_obj_set_width(mb, 560);
}
// short confirmation at the bottom; not modal, disappears by itself
static void toast(const char *msg, uint32_t ms = 2000) {
  lv_obj_t *t = lv_label_create(lv_layer_top());
  lv_label_set_text(t, msg);
  lv_obj_set_style_bg_color(t, theme::TEXT, 0);
  lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
  lv_obj_set_style_text_color(t, theme::BG, 0);
  lv_obj_set_style_radius(t, 12, 0);
  lv_obj_set_style_pad_hor(t, 22, 0);
  lv_obj_set_style_pad_ver(t, 12, 0);
  lv_obj_remove_flag(t, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(t, LV_ALIGN_BOTTOM_MID, 110, -24);  // centred under the settings pane
  lv_obj_delete_delayed(t, ms);
}

// ---------- sections ----------
static void secGeneral() {
  heading(tr(T_SEC_GENERAL));
  slider(K_BRIGHT, tr(T_BRIGHTNESS), 5, 100, cfg::S.brightness);
  slider(K_VOL, tr(T_VOLUME), 0, 100, cfg::S.volume);
  lv_obj_t *dm = seg(row(tr(T_DESIGN), theme::packHasDesign() ? nullptr : tr(T_PACK_HINT)), K_DESIGN, {tr(T_DARK), tr(T_LIGHT)}, cfg::S.light);
  if (!theme::packHasDesign()) lv_obj_add_state(dm, LV_STATE_DISABLED);
  seg(row(tr(T_LANGUAGE), tr(T_LANG_HINT)), K_LANG, {"Deutsch", "English"}, cfg::S.lang == "en");
  int s = 0;
  for (int i = 0; i < 4; i++) if (SAVER_MIN[i] == cfg::S.saverMin) s = i;
  seg(row(tr(T_SAVER), tr(T_SAVER_HINT), true), K_SAVER, {tr(T_OFF), "5 min", "10 min", "30 min"}, s);
  toggle(row(tr(T_FLIP), tr(T_FLIP_HINT)), K_FLIP, cfg::S.flip);
}

static void secSound() {
  heading(tr(T_SEC_SOUND));
  seg(row(tr(T_PRESS_AGAIN), tr(T_PRESS_AGAIN_HINT), true), K_RETRIG, {tr(T_RESTART), tr(T_FINISH), tr(T_STOP)},
      (int)cfg::S.retrigger);
  toggle(row(tr(T_FADE), tr(T_FADE_HINT)), K_FADE, cfg::S.fade);
  note(tr(T_OTHER_STOPS));
}

static void secImages() {
  heading(tr(T_SEC_IMAGES));
  char hint[48];
  snprintf(hint, sizeof hint, tr(T_GRID_HINT), cfg::S.cols * cfg::S.rows - 1);
  int g = 2;
  for (int i = 0; i < 4; i++) if (GRIDS[i][0] == cfg::S.cols && GRIDS[i][1] == cfg::S.rows) g = i;
  seg(row(tr(T_GRID), hint, true), K_GRID, {"3×2", "4×3", "5×3", "6×4"}, g);
  seg(row(tr(T_SIZE), nullptr), K_FIT, {tr(T_FILL), tr(T_FIT)}, !cfg::S.cover);
  toggle(row(tr(T_LABELS), nullptr), K_LABELS, cfg::S.labels);
  toggle(row(tr(T_FRAME), nullptr), K_FRAME, cfg::S.frame);
  actionButton(row(tr(T_SHRINK), tr(T_SHRINK_HINT)), tr(T_START), onShrink, nullptr);
  if (cacheDirty) note(tr(T_APPLY_HINT));
}

static lv_obj_t *chip(lv_obj_t *box, const char *s, bool on, lv_event_cb_t cb, void *ud) {
  lv_obj_t *c = lv_obj_create(box);
  lv_obj_remove_style_all(c);
  lv_obj_set_size(c, LV_SIZE_CONTENT, 44);
  lv_obj_set_style_pad_hor(c, 14, 0);
  lv_obj_set_style_radius(c, 8, 0);
  lv_obj_set_style_bg_color(c, on ? theme::ACCENT : theme::PANEL, 0);
  lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(c, theme::LINE, 0);
  lv_obj_set_style_border_width(c, on ? 0 : 1, 0);
  lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t *l = text(c, s, hw::fontSmall, on ? theme::ON_ACCENT : theme::TEXT);
  lv_obj_center(l);
  lv_obj_add_event_cb(c, cb, LV_EVENT_CLICKED, ud);
  return c;
}

static lv_obj_t *flowBox(lv_obj_t *r) {
  lv_obj_t *box = lv_obj_create(r);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_style_pad_gap(box, 8, 0);
  return box;
}

static void secTheme() {
  heading(tr(T_SEC_THEME));
  lv_obj_t *pr = row(tr(T_PACK), tr(T_PACK_HINT), true);
  lv_obj_t *pb = flowBox(pr);
  packKeys.clear();
  for (auto &p : theme::packs()) {
    packKeys.push_back(p.key);
    chip(pb, p.name.c_str(), p.key == cfg::S.pack, onPack, (void *)(intptr_t)(packKeys.size() - 1));
  }
  lv_obj_t *r = row(tr(T_ACCENT), nullptr, true);
  lv_obj_t *box = lv_obj_create(r);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_style_pad_gap(box, 14, 0);
  lv_obj_set_style_pad_all(box, 6, 0);
  for (int i = 0; i < theme::ACCENT_COUNT; i++) {
    lv_obj_t *c = lv_obj_create(box);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, 48, 48);
    lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(theme::ACCENTS[i]), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    if (theme::ACCENTS[i] == cfg::S.accent) {
      lv_obj_set_style_outline_color(c, theme::TEXT, 0);
      lv_obj_set_style_outline_width(c, 3, 0);
      lv_obj_set_style_outline_pad(c, 3, 0);
    }
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(c, onAccent, LV_EVENT_CLICKED, (void *)(intptr_t)i);
  }
  toggle(row(tr(T_PAGECOL), tr(T_PAGECOL_HINT)), K_PAGECOL, cfg::S.pageColor);
  toggle(row(tr(T_IMGBORDER), tr(T_IMGBORDER_HINT)), K_IMGBORDER, cfg::S.imageBorder);
  seg(row(tr(T_SHAPE), nullptr, true), K_SHAPE, {tr(T_SQUARE), tr(T_ROUNDED), tr(T_CIRCLE), tr(T_ARCADE)}, cfg::S.shape);
  if (cacheDirty) note(tr(T_APPLY_HINT));
}

static void secAnim() {
  heading(tr(T_SEC_ANIM));
  toggle(row(tr(T_ANIM), tr(T_ANIM_HINT)), K_ANIM, cfg::S.anim);
  seg(row(tr(T_PRESSFX), nullptr, true), K_PRESSFX,
      {tr(T_FX_GLOW), tr(T_FX_PRESS), tr(T_FX_BOUNCE), tr(T_FX_WOBBLE), tr(T_FX_RIPPLE), tr(T_FX_CONFETTI)}, cfg::S.pressFx);
  seg(row(tr(T_PROGRESS), nullptr), K_PROGRESS, {tr(T_BAR), tr(T_RING)}, cfg::S.ring);
  toggle(row(tr(T_EQ), tr(T_EQ_HINT)), K_EQ, cfg::S.eq);
  toggle(row(tr(T_IDLE), tr(T_IDLE_HINT)), K_IDLE, cfg::S.idleGags);
  toggle(row(tr(T_GIF), tr(T_GIF_HINT)), K_GIF, cfg::S.gif);
}

static void secMode(int sec) {
  heading(tr(sec == SEC_EDIT ? T_SEC_EDIT : T_SEC_SORT));
  lv_obj_t *r = row(tr(sec == SEC_EDIT ? T_EDIT_HINT : T_SORT_HINT), nullptr);
  char s[32];
  snprintf(s, sizeof s, "%s " LV_SYMBOL_RIGHT, tr(T_OPEN));
  actionButton(r, s, onOpenMode, (void *)(intptr_t)sec);
}

static void apStatusText() {
  if (!apStatus) return;
  if (!web::active()) { lv_label_set_text(apStatus, ""); return; }
  int n = web::clients();
  if (n) lv_label_set_text_fmt(apStatus, tr(T_AP_CLIENTS), n);
  else lv_label_set_text(apStatus, tr(T_AP_WAIT));
}

static void qr(lv_obj_t *parent, const String &data, const char *caption) {
  lv_obj_t *c = lv_obj_create(parent);
  lv_obj_remove_style_all(c);
  lv_obj_set_size(c, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(c, 6, 0);
  lv_obj_t *q = lv_qrcode_create(c);
  lv_qrcode_set_size(q, 170);
  lv_qrcode_set_dark_color(q, lv_color_black());
  lv_qrcode_set_light_color(q, lv_color_white());
  lv_qrcode_update(q, data.c_str(), data.length());
  lv_obj_set_style_border_color(q, lv_color_white(), 0);  // quiet zone
  lv_obj_set_style_border_width(q, 8, 0);
  text(c, caption, hw::fontSmall, theme::DIM);
}

static void secWifi() {
  heading(tr(T_SEC_WIFI));
  toggle(row(tr(T_AP), tr(T_AP_HINT)), K_AP, web::active());
  info(tr(T_WIFI_NAME), web::ssid());
  lv_obj_t *pr = row(tr(T_PASSWORD), nullptr);
  lv_obj_t *box = lv_obj_create(pr);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(box, 12, 0);
  text(box, web::password().c_str(), hw::fontMid, theme::TEXT);
  if (!web::active()) actionButton(box, tr(T_NEW), onApPass, nullptr);
  info(tr(T_ADDRESS), web::url());
  int s = 1;
  for (int i = 0; i < 3; i++) if (APOFF_MIN[i] == cfg::S.apOffMin) s = i;
  seg(row(tr(T_AUTO_OFF), tr(T_AUTO_OFF_HINT)), K_APOFF, {"5 min", "10 min", "30 min"}, s);
  if (web::active()) {
    lv_obj_t *st = row(tr(T_AP_ACTIVE), nullptr);
    apStatus = text(st, "", hw::fontMid, theme::ACCENT);
    apStatusText();
    lv_obj_t *qrs = lv_obj_create(pane);
    lv_obj_remove_style_all(qrs);
    lv_obj_set_size(qrs, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(qrs, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(qrs, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_ver(qrs, 12, 0);
    qr(qrs, "WIFI:T:WPA;S:" + web::ssid() + ";P:" + web::password() + ";;", tr(T_QR_JOIN));
    qr(qrs, web::url(), tr(T_QR_OPEN));
    lv_obj_t *r = row("", nullptr);
    actionButton(r, tr(T_AP_STOP), onApStop, nullptr);
  }
}

static void secStats() {
  heading(tr(T_SEC_STATS));
  char since[48] = "";
  if (stats::since().length()) snprintf(since, sizeof since, tr(T_SINCE), stats::since().c_str());
  lv_obj_t *r = row(tr(T_TOTAL), since);
  lv_obj_t *t = text(r, String(stats::total()).c_str(), hw::fontBig, theme::ACCENT);
  (void)t;
  auto top = stats::top(10);
  if (top.empty()) note(tr(T_NO_PRESSES));
  uint32_t mx = top.empty() ? 1 : top[0].second;
  int n = 1;
  for (auto &kv : top) {
    int i = cfg::indexOf(kv.first);
    String name = String(n++) + ". " + (i >= 0 ? cfg::buttons[i].label : kv.first);
    lv_obj_t *line = lv_obj_create(pane);
    lv_obj_remove_style_all(line);
    lv_obj_set_size(line, lv_pct(100), 30);
    lv_obj_t *nl = text(line, name.c_str(), hw::fontSmall, theme::TEXT);
    lv_label_set_long_mode(nl, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(nl, 190);
    lv_obj_align(nl, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *bar = lv_obj_create(line);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, max<int>(4, 240 * kv.second / mx), 12);
    lv_obj_set_style_radius(bar, 6, 0);
    lv_obj_set_style_bg_color(bar, theme::ACCENT, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_align(bar, LV_ALIGN_LEFT_MID, 200, 0);
    lv_obj_t *cl = text(line, String(kv.second).c_str(), hw::fontSmall, theme::DIM);
    lv_obj_align(cl, LV_ALIGN_RIGHT_MID, 0, 0);
  }
  lv_obj_t *rr = row(tr(T_STATS_HINT), nullptr);
  actionButton(rr, tr(T_RESET), onStatsReset, nullptr);
}

static void secInfo() {
  heading(tr(T_SEC_INFO));
  info(tr(T_FIRMWARE), "v" FW_VERSION);
  info(tr(T_SD_CARD), String(hw::sdClockHz() / 1000000) + " MHz · " + String((uint32_t)(SD.usedBytes() / 1048576)) +
                          " / " + String((uint32_t)(SD.cardSize() / 1048576)) + " MB");
  info(tr(T_SOUNDS_IMAGES), String(cfg::counts.sounds) + " MP3 · " + String(cfg::counts.images) + " PNG/JPG · " +
                                String(cfg::counts.gifs) + " GIF");
  info(tr(T_BUTTONS), String(cfg::buttons.size()));
  info(tr(T_PAGES), String(board::pages()) + "  (" + String(cfg::S.cols) + "×" + String(cfg::S.rows) + ")");
  int m = cfg::missingCount();
  info(tr(T_MISSING), m ? String(m) : String(tr(T_NONE)));
  heading(tr(T_SYSTEM));
  actionButton(row(tr(T_BACKUP), tr(T_BACKUP_HINT)), tr(T_SAVE_BTN), onBackup, nullptr);
  lv_obj_t *rb = actionButton(row(tr(T_RESTORE), cfg::hasBackup() ? tr(T_RESTORE_HINT) : tr(T_NO_BACKUP)), tr(T_LOAD_BTN), onRestore, nullptr);
  if (!cfg::hasBackup()) lv_obj_add_state(rb, LV_STATE_DISABLED);
  actionButton(row(tr(T_FACTORY), tr(T_FACTORY_HINT)), tr(T_RESET), onFactory, nullptr);
}

static void buildPane() {
  apStatus = nullptr;
  lv_obj_clean(pane);
  maps.clear();  // only after the widgets using them are gone (deleting a button matrix still reads its map)
  for (int i = 0; i < SEC_COUNT; i++) {
    if (i == curSec) lv_obj_add_state(nav[i], LV_STATE_CHECKED);
    else lv_obj_remove_state(nav[i], LV_STATE_CHECKED);
  }
  switch (curSec) {
    case SEC_GENERAL: secGeneral(); break;
    case SEC_SOUND: secSound(); break;
    case SEC_IMAGES: secImages(); break;
    case SEC_THEME: secTheme(); break;
    case SEC_ANIM: secAnim(); break;
    case SEC_EDIT: case SEC_SORT: secMode(curSec); break;
    case SEC_WIFI: secWifi(); break;
    case SEC_STATS: secStats(); break;
    default: secInfo(); break;
  }
  lv_obj_scroll_to_y(pane, 0, LV_ANIM_OFF);
}

// ---------- events ----------
static void rebuildAsync(void *) { if (scr) build(); }  // whole screen (design/accent/language changed)
static void paneAsync(void *) { if (scr) buildPane(); }

static void onChange(lv_event_t *e) {
  Key k = (Key)(intptr_t)lv_event_get_user_data(e);
  lv_obj_t *o = (lv_obj_t *)lv_event_get_target(e);
  bool on = lv_obj_has_state(o, LV_STATE_CHECKED);
  int sel = 0, v = 0;
  if (lv_obj_check_type(o, &lv_buttonmatrix_class)) sel = lv_buttonmatrix_get_selected_button(o);
  if (lv_obj_check_type(o, &lv_slider_class)) {
    v = lv_slider_get_value(o);
    lv_label_set_text_fmt((lv_obj_t *)lv_obj_get_user_data(o), "%d %%", v);
  }
  cfgDirty = true;
  switch (k) {
    case K_BRIGHT: cfg::S.brightness = v; hw::setBrightness(v); break;
    case K_VOL: cfg::S.volume = v; board::applyVolume(); break;
    case K_DESIGN:
      if (cfg::S.light == (sel == 1)) return;
      cfg::S.light = sel == 1; theme::apply(); cacheDirty = true; lv_async_call(rebuildAsync, nullptr); break;
    case K_LANG: {
      String l = sel == 1 ? "en" : "de";
      if (l == cfg::S.lang) return;
      cfg::S.lang = l; i18nSetLang(l); pageDirty = true; lv_async_call(rebuildAsync, nullptr); break;
    }
    case K_SAVER: cfg::S.saverMin = SAVER_MIN[sel]; break;
    case K_RETRIG: cfg::S.retrigger = (cfg::Retrigger)sel; break;
    case K_FADE: cfg::S.fade = on; player::setFade(on); break;
    case K_GRID:
      if (cfg::S.cols == GRIDS[sel][0] && cfg::S.rows == GRIDS[sel][1]) return;
      cfg::S.cols = GRIDS[sel][0]; cfg::S.rows = GRIDS[sel][1]; cacheDirty = true; lv_async_call(paneAsync, nullptr); break;
    case K_FIT: cfg::S.cover = sel == 0; cacheDirty = true; lv_async_call(paneAsync, nullptr); break;
    case K_LABELS:
      cfg::S.labels = on;
      if (cfg::S.frame) cacheDirty = true; else pageDirty = true;  // with frame the image area shrinks
      break;
    case K_FRAME: cfg::S.frame = on; cacheDirty = true; lv_async_call(paneAsync, nullptr); break;
    case K_SHAPE: cfg::S.shape = sel; cacheDirty = true; lv_async_call(paneAsync, nullptr); break;
    case K_ANIM: cfg::S.anim = on; break;
    case K_GIF: cfg::S.gif = on; break;
    case K_PAGECOL: cfg::S.pageColor = on; pageDirty = true; break;
    case K_IMGBORDER: cfg::S.imageBorder = on; pageDirty = true; break;
    case K_PRESSFX: cfg::S.pressFx = sel; break;
    case K_PROGRESS: cfg::S.ring = sel == 1; pageDirty = true; break;
    case K_EQ: cfg::S.eq = on; pageDirty = true; break;
    case K_IDLE: cfg::S.idleGags = on; break;
    case K_FLIP: cfg::S.flip = on; hw::setFlip(on); break;
    case K_APOFF: cfg::S.apOffMin = APOFF_MIN[sel]; break;
    case K_AP:
      if (on) {
        if (!web::start()) toast(tr(T_AP_FAIL));
      } else web::stop();
      lv_async_call(paneAsync, nullptr);
      break;
    default: break;
  }
  Serial.printf("[ui] setting %d -> sel %d / %s / %d\n", (int)k, sel, on ? "on" : "off", v);
}

static void onAccent(lv_event_t *e) {
  cfg::S.accent = theme::ACCENTS[(int)(intptr_t)lv_event_get_user_data(e)];
  theme::apply();
  cfgDirty = pageDirty = true;
  Serial.printf("[ui] accent #%06lx\n", (unsigned long)cfg::S.accent);
  lv_async_call(rebuildAsync, nullptr);
}

static void onPack(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (i < 0 || i >= (int)packKeys.size() || packKeys[i] == cfg::S.pack) return;
  cfg::S.pack = packKeys[i];
  uint32_t a = theme::packAccent(cfg::S.pack);  // a pack brings its accent colour (mockup)
  if (a) cfg::S.accent = a;
  theme::apply();
  cfgDirty = cacheDirty = true;
  Serial.printf("[ui] theme pack %s\n", cfg::S.pack.c_str());
  lv_async_call(rebuildAsync, nullptr);
}

static void onApPass(lv_event_t *) {
  web::newPassword();
  buildPane();
}

static void onApStop(lv_event_t *) {
  web::stop();
  cfg::rescan();
  cacheDirty = true;
  buildPane();
  if (!cfg::newSounds.empty()) board::offerNewSounds();
}

static void onStatsReset(lv_event_t *) {
  confirm(tr(T_SEC_STATS), tr(T_RESET_STATS_ASK), tr(T_RESET), [] { stats::reset(); if (scr) buildPane(); });
}

static void onBackup(lv_event_t *) {
  if (cfgDirty) { cfg::save(); cfgDirty = false; }
  toast(cfg::backup() ? tr(T_DONE_OK) : "Error");
  buildPane();
}

static void onRestore(lv_event_t *) {
  confirm(tr(T_RESTORE), tr(T_RESTORE_ASK), tr(T_LOAD_BTN), [] {
    stats::flush();
    if (cfg::restore()) { delay(200); ESP.restart(); }
  });
}

static void onFactory(lv_event_t *) {
  confirm(tr(T_FACTORY), tr(T_RESET_ASK), tr(T_RESET), [] {
    cfg::resetSettings();
    i18nSetLang(cfg::S.lang);
    hw::setBrightness(cfg::S.brightness);
    player::setFade(cfg::S.fade);
    theme::apply();
    cfgDirty = cacheDirty = true;
    if (scr) build();
  });
}

static lv_obj_t *shrinkBar = nullptr;
static void shrinkProgress(int done, int total) {
  if (shrinkBar) lv_bar_set_value(shrinkBar, done * 100 / max(1, total), LV_ANIM_OFF);
  lv_refr_now(nullptr);
}

static void onShrink(lv_event_t *) {
  confirm(tr(T_SHRINK), tr(T_SHRINK_ASK), tr(T_START), [] {
    lv_obj_t *mb = lv_msgbox_create(nullptr);
    lv_msgbox_add_text(mb, tr(T_SHRINKING));
    shrinkBar = lv_bar_create(lv_msgbox_get_content(mb));
    lv_obj_set_size(shrinkBar, 400, 12);
    lv_obj_set_width(mb, 480);
    lv_refr_now(nullptr);
    int changed = 0, skipped = 0;
    imgcache::shrinkAll(shrinkProgress, changed, skipped);
    shrinkBar = nullptr;
    lv_msgbox_close(mb);
    cfg::rescan();
    if (changed) cacheDirty = true;
    char buf[96];
    snprintf(buf, sizeof buf, tr(T_SHRINK_DONE), changed, skipped);
    toast(buf, 4000);
  });
}

static void apTick(lv_timer_t *) {
  if (!scr || curSec != SEC_WIFI) return;
  if (web::stoppedByTimeout || (apStatus && !web::active())) { web::stoppedByTimeout = false; buildPane(); return; }
  apStatusText();
}

static void leave(board::Mode m);

static void onNav(lv_event_t *e) {
  int s = (int)(intptr_t)lv_event_get_user_data(e);
  if (s == SEC_EDIT || s == SEC_SORT) {  // "›" entries open the mode directly (mockup)
    curSec = s;
    leave(s == SEC_EDIT ? board::Mode::Edit : board::Mode::Sort);
    return;
  }
  curSec = s;
  Serial.printf("[ui] section %d\n", s);
  buildPane();
}

static void onOpenMode(lv_event_t *e) {
  int s = (int)(intptr_t)lv_event_get_user_data(e);
  leave(s == SEC_EDIT ? board::Mode::Edit : board::Mode::Sort);
}

static void onBack(lv_event_t *) { back(); }

static void leave(board::Mode m) {
  lv_obj_t *old = scr;
  scr = nullptr;
  board::setMode(m);
  if (cacheDirty) board::rebuild();
  else if (pageDirty) board::refresh();
  if (cfgDirty) cfg::save();
  stats::flush();
  cacheDirty = pageDirty = cfgDirty = false;
  board::show();
  lv_obj_delete_async(old);
  Serial.printf("[ui] back to board (%s)\n", m == board::Mode::Play ? "play" : m == board::Mode::Edit ? "edit" : "sort");
  hw::logMem("left settings");
}

void back() {
  if (scr) leave(board::Mode::Play);
}

// ---------- screen ----------
static void build() {
  lv_obj_t *old = scr;
  std::vector<std::vector<const char *>> oldMaps;
  oldMaps.swap(maps);  // the old screen's button matrices read their maps until they are deleted below
  scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, theme::BG, 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *side = lv_obj_create(scr);
  lv_obj_remove_style_all(side);
  lv_obj_set_size(side, SIDE_W, LCD_H);
  lv_obj_set_style_bg_color(side, theme::PANEL, 0);
  lv_obj_set_style_bg_opa(side, LV_OPA_COVER, 0);
  lv_obj_set_style_border_side(side, LV_BORDER_SIDE_RIGHT, 0);
  lv_obj_set_style_border_width(side, 1, 0);
  lv_obj_set_style_border_color(side, theme::LINE, 0);
  lv_obj_set_style_pad_all(side, 6, 0);
  lv_obj_set_style_pad_row(side, 0, 0);
  lv_obj_set_flex_flow(side, LV_FLEX_FLOW_COLUMN);
  lv_obj_remove_flag(side, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *t = text(side, tr(T_SETTINGS), hw::fontMid, theme::DIM);
  lv_obj_set_style_pad_all(t, 8, 0);
  static const StrId NAMES[SEC_COUNT] = {T_SEC_GENERAL, T_SEC_SOUND, T_SEC_IMAGES, T_SEC_THEME, T_SEC_ANIM,
                                         T_SEC_EDIT, T_SEC_SORT, T_SEC_WIFI, T_SEC_STATS, T_SEC_INFO};
  for (int i = 0; i < SEC_COUNT; i++) {
    lv_obj_t *b = lv_obj_create(side);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, lv_pct(100), 36);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_pad_hor(b, 10, 0);
    lv_obj_set_style_bg_color(b, theme::ACCENT, LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(b, theme::LINE, LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *l = text(b, tr(NAMES[i]), hw::fontSmall, theme::TEXT);
    lv_obj_set_style_text_color(l, theme::ON_ACCENT, LV_STATE_CHECKED);
    lv_obj_add_flag(l, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
    if (i == SEC_EDIT || i == SEC_SORT) {
      lv_obj_t *a = text(b, LV_SYMBOL_RIGHT, &lv_font_montserrat_14, theme::DIM);
      lv_obj_align(a, LV_ALIGN_RIGHT_MID, 0, 0);
    }
    lv_obj_add_event_cb(b, onNav, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    nav[i] = b;
  }
  lv_obj_t *bk = lv_obj_create(side);
  lv_obj_remove_style_all(bk);
  lv_obj_set_size(bk, lv_pct(100), 44);
  lv_obj_set_style_radius(bk, 8, 0);
  lv_obj_set_style_bg_color(bk, theme::LINE, 0);
  lv_obj_set_style_bg_opa(bk, LV_OPA_COVER, 0);
  lv_obj_set_style_margin_top(bk, 8, 0);
  lv_obj_add_flag(bk, LV_OBJ_FLAG_CLICKABLE);
  char bt[40];
  snprintf(bt, sizeof bt, LV_SYMBOL_LEFT " %s", tr(T_BACK_BOARD));
  lv_obj_t *bl = text(bk, bt, hw::fontSmall, theme::TEXT);
  lv_obj_center(bl);
  lv_obj_add_event_cb(bk, onBack, LV_EVENT_CLICKED, nullptr);

  pane = lv_obj_create(scr);
  lv_obj_remove_style_all(pane);
  lv_obj_set_size(pane, LCD_W - SIDE_W, LCD_H);
  lv_obj_set_pos(pane, SIDE_W, 0);
  lv_obj_set_style_pad_hor(pane, 22, 0);
  lv_obj_set_style_pad_ver(pane, 16, 0);
  lv_obj_set_flex_flow(pane, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_scroll_dir(pane, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(pane, LV_SCROLLBAR_MODE_ACTIVE);

  buildPane();
  lv_screen_load(scr);
  if (old) lv_obj_delete(old);
}

void reload() {  // settings changed from the web UI while the screen is open
  if (scr) build();
}

void show(int section) {
  static lv_timer_t *t = nullptr;
  if (!t) t = lv_timer_create(apTick, 1000, nullptr);
  if (section >= 0 && section < SEC_COUNT) curSec = section;
  if (curSec == SEC_EDIT || curSec == SEC_SORT) {}  // shown as pane with "Öffnen" (after "Fertig")
  build();
  Serial.printf("[ui] settings shown (section %d)\n", curSec);
}

}  // namespace settings
