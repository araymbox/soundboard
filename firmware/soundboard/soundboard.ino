// Soundboard v2 firmware for Freenove FNK0115Q (ESP32-S3 N16R8, 5" 800x480 RGB, GT911, NS4168, SD).
// Structure: ADR-031. Milestone 1 = board core; milestone 2 = settings, editor, sort, screensaver (ADR-032);
// milestone 3 = WiFi web UI, statistics, themes, effects, chain/trim/speed (ADR-033).
//
// Serial test commands (921600 baud, one per line): tap X Y | swipe left|right | drag X0 Y0 X1 Y1 [holdReads] |
// press N | page N | gear | sec N | back | mode play|edit|sort | edit N | grid CxR | mem | clip 0|1 | dump X Y W H | shot | idle | sortid | forget N |
// set {json settings} | btn N {json button} | ap on|off | stats | rescan | levels | list (buttons with resolved files) | shotraw

#include <Arduino.h>
#include <SD.h>
#include <lvgl.h>
#include <ArduinoJson.h>
#include "board_config.h"
#include "hw.h"
#include "app_config.h"
#include "audio_player.h"
#include "i18n.h"
#include "ui_board.h"
#include "ui_settings.h"
#include "ui_editor.h"
#include "theme.h"
#include "stats.h"
#include "web.h"
#include "image_cache.h"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

static bool sdOk = false;

static void showNoSd() {
  lv_obj_t *s = lv_screen_active();
  lv_obj_set_style_bg_color(s, theme::BG, 0);
  lv_obj_t *l = lv_label_create(s);
  lv_label_set_text(l, tr(T_NO_SD));
  lv_obj_set_style_text_font(l, hw::fontMid, 0);
  lv_obj_set_style_text_color(l, theme::TEXT, 0);
  lv_obj_center(l);
}

static void handleCommand(String cmd) {
  cmd.trim();
  if (!cmd.length()) return;
  Serial.printf("[cmd] %s\n", cmd.c_str());
  int a = 0, b = 0, c = 0, d = 0, e = 0;
  if (sscanf(cmd.c_str(), "tap %d %d", &a, &b) == 2) hw::injectTap(a, b);
  else if (cmd == "swipe left") hw::injectSwipe(-320);
  else if (cmd == "swipe right") hw::injectSwipe(320);
  else if (sscanf(cmd.c_str(), "press %d", &a) == 1) board::press(a);
  else if (sscanf(cmd.c_str(), "page %d", &a) == 1) board::gotoPage(a - 1);
  else if (cmd == "gear") settings::show();
  else if (sscanf(cmd.c_str(), "sec %d", &a) == 1) settings::show(a);
  else if (cmd == "back") settings::back();
  else if (cmd == "mode play") board::setMode(board::Mode::Play);
  else if (cmd == "mode edit") board::setMode(board::Mode::Edit);
  else if (cmd == "mode sort") board::setMode(board::Mode::Sort);
  else if (sscanf(cmd.c_str(), "edit %d", &a) == 1) editor::open(a);
  else if (sscanf(cmd.c_str(), "drag %d %d %d %d %d", &a, &b, &c, &d, &(e = 3)) >= 4) hw::injectDrag(a, b, c, d, e);
  else if (cmd == "idle") hw::idleNow();
  else if (cmd == "sortid") board::resetOrderById();
  else if (sscanf(cmd.c_str(), "forget %d", &a) == 1 && a >= 0 && a < (int)cfg::buttons.size()) {
    // test hook for the new-file dialog: drop a button from config.json and restart
    cfg::buttons.erase(cfg::buttons.begin() + a);
    cfg::save();
    ESP.restart();
  }
  else if (cmd == "shot") hw::dumpScreen(0, 0, LCD_W, LCD_H);
  else if (cmd == "shotraw") hw::dumpScreen(0, 0, LCD_W, LCD_H, true);  // as the panel shows it (upside down when rotated)
  else if (cmd.startsWith("set {")) {  // same partial settings JSON as the web UI
    bool cache = false, th = false;
    if (cfg::applySettingsJson(cmd.c_str() + 4, cache, th)) {
      i18nSetLang(cfg::S.lang);
      hw::setFlip(cfg::S.flip);
      if (th) theme::apply();
      if (cache) board::rebuild(); else board::refresh();
    } else Serial.println("[cmd] bad json");
  }
  else if (sscanf(cmd.c_str(), "btn %d", &a) == 1 && a >= 0 && a < (int)cfg::buttons.size() && cmd.indexOf('{') > 0) {
    JsonDocument d;  // rate / trim / chain / db for tests
    if (!deserializeJson(d, cmd.c_str() + cmd.indexOf('{'))) {
      cfg::Button &b = cfg::buttons[a];
      b.rate = d["rate"] | b.rate;
      if (d["trim"].is<JsonArray>()) { b.trimS = d["trim"][0]; b.trimE = d["trim"][1]; }
      if (d["chain"].is<JsonArray>()) { b.chain.clear(); for (JsonVariant v : d["chain"].as<JsonArray>()) b.chain.push_back(v.as<const char *>()); }
      Serial.printf("[cmd] %s rate %u trim %.2f-%.2f chain %d\n", b.id.c_str(), b.rate, b.trimS, b.trimE, (int)b.chain.size());
    }
  }
  else if (cmd == "ap on") web::start();
  else if (cmd == "ap off") web::stop();
  else if (cmd == "stats") Serial.println(stats::json());
  else if (cmd == "list") {
    for (int i = 0; i < (int)cfg::buttons.size(); i++)
      Serial.printf("[list] %2d %s img=%s snd=%s\n", i, cfg::buttons[i].id.c_str(), cfg::buttons[i].image.c_str(), cfg::buttons[i].sound.c_str());
  }
  else if (cmd == "rescan") { cfg::rescan(); board::rebuild(); }
  else if (cmd == "levels") { uint8_t l[5]; player::levels(l); Serial.printf("[eq] %u %u %u %u %u\n", l[0], l[1], l[2], l[3], l[4]); }
  else if (sscanf(cmd.c_str(), "grid %dx%d", &a, &b) == 2) {
    cfg::S.cols = a; cfg::S.rows = b;
    board::rebuild();
    hw::logMem("after grid change");
  } else if (cmd == "mem") hw::logMem("now");
  else if (sscanf(cmd.c_str(), "clip %d", &a) == 1) board::clipCorner = a;
  else if (sscanf(cmd.c_str(), "dump %d %d %d %d", &a, &b, &c, &d) == 4) hw::dumpScreen(a, b, c, d);
  else Serial.println("[cmd] unknown");
}

static void pollSerial() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') { handleCommand(line); line = ""; }
    else if (line.length() < 400) line += c;  // room for "set {json}" / "btn N {json}"
  }
}

void setup() {
  Serial.begin(921600);  // fast enough for full-screen dumps (`shot`, ~20 s)
  delay(200);
  Serial.printf("\n\n=== Soundboard v2 firmware v%s ===\n", FW_VERSION);
  hw::logMem("boot");
  web::initLock();
  hw::beginTouch();  // before I2S takes IO18
  sdOk = hw::beginSd();
  if (sdOk) { cfg::load(); stats::load(); }
  i18nSetLang(cfg::S.lang);
  player::begin();
  hw::beginDisplay();
  hw::setFlip(cfg::S.flip);  // before anything is drawn
  hw::setBrightness(cfg::S.brightness);
  theme::apply();
  player::setFade(cfg::S.fade);
  if (sdOk) { board::begin(); board::offerNewSounds(); }
  else showNoSd();
  hw::logMem("setup done");
}

void loop() {
  web::lock();  // the web server task changes config/LVGL state only while holding this lock
  pollSerial();
  web::applyPending();
  web::tick();
  stats::tick();
  // screensaver: a running sound or an open hotspot with a connected phone keeps the screen on
  hw::saverTick(cfg::S.saverMin, sdOk && (board::playing() || web::clients() > 0));
  uint32_t wait = lv_timer_handler();
  web::unlock();
  delay(min<uint32_t>(wait, 5));
}
