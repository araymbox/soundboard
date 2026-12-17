#include "ui_editor.h"
#include "ui_board.h"
#include "board_config.h"
#include "app_config.h"
#include "audio_player.h"
#include "image_cache.h"
#include "i18n.h"
#include "hw.h"
#include <Arduino.h>

namespace editor {

static lv_obj_t *dlg = nullptr, *ta = nullptr, *kb = nullptr, *volLbl = nullptr, *rateLbl = nullptr, *ddSnd = nullptr, *ddImg = nullptr;
static int curIdx = -1, curDb = 0, curRate = 100;
static uint32_t previewSeq = 0;

// German QWERTZ layout with umlauts (LVGL's default map has none); mode keys use LVGL's literal names
#define KB_KEY(w) ((lv_buttonmatrix_ctrl_t)(LV_BUTTONMATRIX_CTRL_POPOVER | (w)))
#define KB_CTRL(w) ((lv_buttonmatrix_ctrl_t)(LV_KEYBOARD_CTRL_BUTTON_FLAGS | (w)))
#define KB_CHK(w) ((lv_buttonmatrix_ctrl_t)(LV_BUTTONMATRIX_CTRL_CHECKED | (w)))
static const char *const MAP_LC[] = {"1#", "q", "w", "e", "r", "t", "z", "u", "i", "o", "p", "ü", LV_SYMBOL_BACKSPACE, "\n",
                                     "ABC", "a", "s", "d", "f", "g", "h", "j", "k", "l", "ö", "ä", LV_SYMBOL_OK, "\n",
                                     "-", "y", "x", "c", "v", "b", "n", "m", ".", ",", "ß", "!", "\n",
                                     LV_SYMBOL_KEYBOARD, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, ""};
static const char *const MAP_UC[] = {"1#", "Q", "W", "E", "R", "T", "Z", "U", "I", "O", "P", "Ü", LV_SYMBOL_BACKSPACE, "\n",
                                     "abc", "A", "S", "D", "F", "G", "H", "J", "K", "L", "Ö", "Ä", LV_SYMBOL_OK, "\n",
                                     "-", "Y", "X", "C", "V", "B", "N", "M", ".", ",", "?", "'", "\n",
                                     LV_SYMBOL_KEYBOARD, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, ""};
static const lv_buttonmatrix_ctrl_t CTRL[] = {
    KB_CTRL(5), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_CHK(6),
    KB_CTRL(5), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_KEY(4), KB_CTRL(6),
    KB_KEY(1), KB_KEY(1), KB_KEY(1), KB_KEY(1), KB_KEY(1), KB_KEY(1), KB_KEY(1), KB_KEY(1), KB_KEY(1), KB_KEY(1), KB_KEY(1), KB_KEY(1),
    KB_CTRL(2), KB_CHK(2), (lv_buttonmatrix_ctrl_t)8, KB_CHK(2)};

bool isOpen() { return dlg != nullptr; }

static void close() {
  if (previewSeq && player::isActive(previewSeq)) player::stop();
  previewSeq = 0;
  lv_obj_delete_async(dlg);
  dlg = ta = kb = volLbl = rateLbl = ddSnd = ddImg = nullptr;
}

void cancel() { if (dlg) close(); }

// file chosen in a dropdown: "" = found by the button id (index 0)
static String ddFile(lv_obj_t *dd, const std::vector<String> &files) {
  int s = lv_dropdown_get_selected(dd);
  return s > 0 && s <= (int)files.size() ? files[s - 1] : String();
}

static lv_obj_t *fileDropdown(const std::vector<String> &files, const String &cur) {
  String opts = tr(T_FROM_ID);
  int sel = 0;
  for (int i = 0; i < (int)files.size(); i++) {
    opts += "\n" + files[i];
    if (cur.length() && files[i].equalsIgnoreCase(cur)) sel = i + 1;
  }
  lv_obj_t *dd = lv_dropdown_create(dlg);
  lv_dropdown_set_options(dd, opts.c_str());
  lv_dropdown_set_selected(dd, sel);
  lv_obj_set_style_text_font(dd, hw::fontSmall, 0);
  lv_obj_set_style_text_font(lv_dropdown_get_list(dd), hw::fontSmall, 0);
  lv_obj_set_style_max_height(lv_dropdown_get_list(dd), 300, 0);
  return dd;
}

static void showRate() {
  lv_label_set_text_fmt(rateLbl, "%s: %d %%", tr(T_SPEED), curRate);
}

static void showVol() {
  lv_label_set_text_fmt(volLbl, "%s: %+d dB", tr(T_REL_VOL), curDb);
}

static void onCancel(lv_event_t *) {
  Serial.println("[editor] cancel");
  close();
}

static void onSave(lv_event_t *) {
  cfg::Button &b = cfg::buttons[curIdx];
  cfg::setLabel(b, lv_textarea_get_text(ta));
  b.db = curDb;
  b.rate = curRate;
  b.soundFile = ddFile(ddSnd, cfg::soundFiles);
  String img = ddFile(ddImg, cfg::imageFiles);
  bool imgChanged = img != b.imageFile;
  b.imageFile = img;
  cfg::resolve(b);
  Serial.printf("[editor] save %s: label '%s'%s, %+d dB\n", b.id.c_str(), b.label.c_str(), b.customLabel ? "" : " (from file)", b.db);
  cfg::save();
  close();
  if (imgChanged) board::rebuild(); else board::refresh();
}

static void onPreview(lv_event_t *) {
  const cfg::Button &b = cfg::buttons[curIdx];
  String f = ddFile(ddSnd, cfg::soundFiles);
  String path = f.length() ? "/sounds/" + f : b.sound;
  if (!path.length()) return;
  player::Part p{path.c_str(), cfg::volumeFor(b, curDb), (uint8_t)curRate, f.length() ? 0.0f : b.trimS, f.length() ? 0.0f : b.trimE};
  previewSeq = player::play(&p, 1);
}

static void onRate(lv_event_t *e) {
  curRate = lv_slider_get_value((lv_obj_t *)lv_event_get_target(e)) * 10;
  showRate();
}

static void onVol(lv_event_t *e) {
  curDb = lv_slider_get_value((lv_obj_t *)lv_event_get_target(e));
  showVol();
  if (previewSeq && player::isActive(previewSeq)) player::setVolume(previewSeq, cfg::volumeFor(cfg::buttons[curIdx], curDb));
}

static void onTaEvent(lv_event_t *e) {
  lv_event_code_t c = lv_event_get_code(e);
  if (c == LV_EVENT_FOCUSED || c == LV_EVENT_CLICKED) {
    lv_keyboard_set_textarea(kb, ta);
    lv_obj_remove_flag(kb, LV_OBJ_FLAG_HIDDEN);
  } else if (c == LV_EVENT_READY || c == LV_EVENT_CANCEL) {
    lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_state(ta, LV_STATE_FOCUSED);
  }
}

static lv_obj_t *text(lv_obj_t *p, const char *s, const lv_font_t *f, lv_color_t c) {
  lv_obj_t *l = lv_label_create(p);
  lv_label_set_text(l, s);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, c, 0);
  return l;
}

static lv_obj_t *button(lv_obj_t *p, const char *s, bool primary, lv_event_cb_t cb) {
  lv_obj_t *b = lv_button_create(p);
  lv_obj_set_style_bg_color(b, primary ? theme::ACCENT : theme::LINE, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_hor(b, 18, 0);
  lv_obj_set_style_pad_ver(b, 12, 0);
  lv_obj_t *l = text(b, s, hw::fontMid, primary ? theme::ON_ACCENT : theme::TEXT);
  lv_obj_center(l);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
  return b;
}

void open(int idx) {
  if (dlg || idx < 0 || idx >= (int)cfg::buttons.size()) return;
  curIdx = idx;
  const cfg::Button &b = cfg::buttons[idx];
  curDb = b.db;
  curRate = b.rate;
  dlg = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(dlg);
  lv_obj_set_size(dlg, LCD_W, LCD_H);
  lv_obj_set_style_bg_color(dlg, theme::PANEL, 0);
  lv_obj_set_style_bg_opa(dlg, LV_OPA_COVER, 0);
  lv_obj_add_flag(dlg, LV_OBJ_FLAG_CLICKABLE);  // block touches to the board below
  lv_obj_remove_flag(dlg, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *title = text(dlg, tr(T_EDIT_TITLE), hw::fontBig, theme::TEXT);
  lv_obj_set_pos(title, 24, 18);
  lv_obj_t *save = button(dlg, tr(T_SAVE), true, onSave);
  lv_obj_align(save, LV_ALIGN_TOP_RIGHT, -24, 12);
  lv_obj_t *cancel = button(dlg, tr(T_CANCEL), false, onCancel);
  lv_obj_align_to(cancel, save, LV_ALIGN_OUT_LEFT_MID, -12, 0);

  // left: image + preview
  lv_obj_t *img = lv_image_create(dlg);
  if (const void *src = imgcache::get(idx)) lv_image_set_src(img, src);
  lv_obj_set_pos(img, 24, 84);
  lv_obj_t *id = text(dlg, b.id.c_str(), hw::fontSmall, theme::DIM);
  lv_obj_set_width(id, 200);
  lv_label_set_long_mode(id, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_pos(id, 24, 250);
  char pv[48];
  snprintf(pv, sizeof pv, LV_SYMBOL_PLAY " %s", tr(T_PREVIEW));
  lv_obj_t *prev = button(dlg, pv, false, onPreview);
  lv_obj_set_pos(prev, 24, 290);

  // right: label + volume
  const int X = 250, W = LCD_W - X - 24;
  lv_obj_t *ll = text(dlg, tr(T_LABEL), hw::fontMid, theme::TEXT);
  lv_obj_set_pos(ll, X, 80);
  lv_obj_t *lh = text(dlg, tr(T_LABEL_HINT), hw::fontSmall, theme::DIM);
  lv_obj_align_to(lh, ll, LV_ALIGN_OUT_RIGHT_BOTTOM, 12, -2);
  ta = lv_textarea_create(dlg);
  lv_textarea_set_one_line(ta, true);
  lv_textarea_set_max_length(ta, 40);
  lv_textarea_set_text(ta, b.customLabel ? b.label.c_str() : "");
  lv_textarea_set_placeholder_text(ta, cfg::labelFromId(b.id).c_str());
  lv_obj_set_style_text_font(ta, hw::fontMid, 0);
  lv_obj_set_width(ta, W);
  lv_obj_set_pos(ta, X, 110);
  lv_obj_add_event_cb(ta, onTaEvent, LV_EVENT_ALL, nullptr);

  volLbl = text(dlg, "", hw::fontMid, theme::TEXT);
  lv_obj_set_pos(volLbl, X, 172);
  showVol();
  lv_obj_t *sl = lv_slider_create(dlg);
  lv_slider_set_range(sl, -12, 6);
  lv_slider_set_value(sl, curDb, LV_ANIM_OFF);
  lv_obj_set_width(sl, W - 20);
  lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(sl, theme::LINE, 0);
  lv_obj_set_pos(sl, X + 10, 212);
  lv_obj_add_event_cb(sl, onVol, LV_EVENT_VALUE_CHANGED, nullptr);

  // speed = varispeed 50..200 % in 10 % steps (ADR-033)
  rateLbl = text(dlg, "", hw::fontMid, theme::TEXT);
  lv_obj_set_pos(rateLbl, X, 244);
  showRate();
  lv_obj_t *rs = lv_slider_create(dlg);
  lv_slider_set_range(rs, 5, 20);
  lv_slider_set_value(rs, curRate / 10, LV_ANIM_OFF);
  lv_obj_set_width(rs, W - 20);
  lv_obj_set_style_bg_opa(rs, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(rs, theme::LINE, 0);
  lv_obj_set_pos(rs, X + 10, 284);
  lv_obj_add_event_cb(rs, onRate, LV_EVENT_VALUE_CHANGED, nullptr);

  // files (ADR-033: file picker on the device too)
  const int HW = (W - 16) / 2;
  lv_obj_t *sl2 = text(dlg, tr(T_SOUND_FILE), hw::fontSmall, theme::DIM);
  lv_obj_set_pos(sl2, X, 318);
  ddSnd = fileDropdown(cfg::soundFiles, b.soundFile);
  lv_obj_set_width(ddSnd, HW);
  lv_obj_set_pos(ddSnd, X, 342);
  lv_obj_t *il = text(dlg, tr(T_IMAGE_FILE), hw::fontSmall, theme::DIM);
  lv_obj_set_pos(il, X + HW + 16, 318);
  ddImg = fileDropdown(cfg::imageFiles, b.imageFile);
  lv_obj_set_width(ddImg, HW);
  lv_obj_set_pos(ddImg, X + HW + 16, 342);

  String ch = tr(T_CHAIN_WEB);
  if (b.chain.size() || b.trimE > b.trimS) {
    ch = String(tr(T_CHAIN)) + ": ";
    for (size_t i = 0; i < b.chain.size(); i++) {
      int ci = cfg::indexOf(b.chain[i]);
      ch += (i ? ", " : "") + (ci >= 0 ? cfg::buttons[ci].label : b.chain[i]);
    }
    if (!b.chain.size()) ch += "–";
    if (b.trimE > b.trimS) ch += "  ·  " + String(b.trimS, 2) + "–" + String(b.trimE, 2) + " s";
    ch += "  (" + String(tr(T_CHAIN_WEB)) + ")";
  }
  lv_obj_t *cl = text(dlg, ch.c_str(), hw::fontSmall, theme::DIM);
  lv_label_set_long_mode(cl, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(cl, W);
  lv_obj_set_pos(cl, X, 410);

  kb = lv_keyboard_create(dlg);
  lv_obj_set_size(kb, LCD_W, 260);
  lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_TEXT_LOWER, MAP_LC, CTRL);
  lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_TEXT_UPPER, MAP_UC, CTRL);
  lv_keyboard_set_popovers(kb, true);
  lv_obj_set_style_text_font(kb, hw::fontMid, 0);
  lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
  Serial.printf("[editor] open %s\n", b.id.c_str());
}

}  // namespace editor
