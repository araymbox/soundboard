// /config.json (schema v1, ADR-031) + file scan of /sounds and /images (naming: ADR-005).
#pragma once
#include <Arduino.h>
#include <vector>

namespace cfg {

enum class Retrigger : uint8_t { Restart, Finish, Stop };  // ADR-011
enum Shape : uint8_t { SHAPE_SQUARE, SHAPE_ROUND, SHAPE_CIRCLE, SHAPE_ARCADE };  // ADR-022
enum PressFx : uint8_t { FX_GLOW, FX_PRESS, FX_BOUNCE, FX_WOBBLE, FX_RIPPLE, FX_CONFETTI, FX_COUNT };

struct Settings {
  uint8_t volume = 70;       // 0..100 master
  uint8_t cols = 5, rows = 3;  // ADR-025
  Retrigger retrigger = Retrigger::Restart;
  bool fade = true;          // ADR-011
  uint8_t brightness = 80;   // 0..100
  String lang = "de";        // ADR-021
  bool gif = true;           // ADR-023 "GIFs abspielen"
  bool anim = true;          // ADR-010 master switch
  bool labels = false;       // ADR-010, default off
  bool cover = true;         // fill (true) / fit (false), ADR-010
  bool frame = true;         // ADR-010 "Rahmen um Bilder" (mockup default on, ADR-032)
  uint8_t shape = SHAPE_ROUND;  // button shape (ADR-022)
  bool light = false;        // design dark/light (theme pack "std" only)
  uint32_t accent = 0xf5c400;
  uint8_t saverMin = 10;     // screensaver after N minutes, 0 = off (ADR-024/032)
  String pack = "std";       // theme pack: built-in key or "sd:<file>.json" (ADR-033)
  bool pageColor = false;    // tint each page's background (ADR-022)
  bool imageBorder = false;  // border in the image's dominant colour (ADR-022)
  uint8_t pressFx = FX_GLOW; // press effect (ADR-022)
  bool ring = false;         // progress as ring instead of bar
  bool eq = false;           // equalizer bars while playing (ADR-023: default off)
  bool idleGags = false;     // a random button wobbles now and then
  bool flip = false;         // screen turned by 180 deg (board mounted upside down, ADR-038)
  uint8_t apOffMin = 10;     // WiFi hotspot switches off after N minutes without activity (ADR-019)
  String wifiPass;           // hotspot password, generated on first use
};

struct Button {
  String id;          // base name NNNN_name (ADR-005); key of the button
  String label;       // shown text (config label, else derived from the name)
  bool customLabel = false;  // label comes from config.json (saved), not from the file name
  int8_t db = 0;      // per-button volume offset
  uint8_t rate = 100; // playback speed in % (varispeed: tempo and pitch together, ADR-033)
  float trimS = 0, trimE = 0;  // play only [trimS, trimE] seconds (trimE = 0: to the end)
  std::vector<String> chain;   // ids of buttons whose sounds follow (ADR-022 sound chain)
  String soundFile, imageFile; // explicit file names (config "sound"/"image"); "" = found by id
  String sound;       // "/sounds/<file>" or "" if missing
  String image;       // "S:images/<file>" (PNG/JPG) or ""
  String gifBase;     // file name of the GIF in /images ("" if none); variant dir per grid, ADR-029/030
};

struct Counts { int sounds = 0, images = 0, gifs = 0; };

extern Settings S;
extern std::vector<Button> buttons;
extern std::vector<String> pages;      // page names (ADR-014), index = page; "" = no name
extern std::vector<String> newSounds;  // sound files found at boot that are not in config.json (ADR-014)
extern std::vector<String> soundFiles, imageFiles;  // file names in /sounds and /images (last scan, sorted)
extern Counts counts;

bool load();   // scan files, read or create /config.json
bool save();   // write settings + button order (temp file + rename); unknown keys are kept
void rescan(); // re-scan files and re-resolve every button's files (after uploads); newSounds updated
void addNewSounds();  // append newSounds as buttons (caller saves and rebuilds the image cache)
void move(int from, int to);  // insert-and-shift (ADR-008)
int indexOf(const String &id);
String labelFromId(const String &id);
void setLabel(Button &b, const String &label);  // "" = back to the name from the file
void resolve(Button &b);          // find sound/image/GIF files for b (from soundFile/imageFile or the id)
Button makeButton(const String &id);
String gifPath(const Button &b);  // "S:..." GIF for the current grid, "" if none/not animated in this grid
uint8_t volumeFor(const Button &b, int db);
inline uint8_t volumeFor(const Button &b) { return volumeFor(b, b.db); }
int missingCount();
String pageName(int p);           // stored name or ""
void resetSettings();             // factory reset: settings to defaults, buttons and files stay (ADR-014)
bool backup();                    // copy /config.json to /backup/config.json (ADR-014)
bool restore();                   // /backup/config.json -> /config.json (caller restarts)
bool hasBackup();

// JSON helpers for the web UI (ADR-026): same keys as config.json
String settingsJson();
bool applySettingsJson(const char *json, bool &needCache, bool &needTheme);  // partial update
}  // namespace cfg
