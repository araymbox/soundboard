#include "app_config.h"
#include "board_config.h"
#include <SD.h>
#include <ArduinoJson.h>
#include <map>
#include <algorithm>
#include <math.h>

namespace cfg {

Settings S;
std::vector<Button> buttons;
std::vector<String> newSounds;
Counts counts;
static std::map<String, String> sndFiles, imgFiles, gifFiles;  // base name -> file name (last scan)
std::vector<String> pages, soundFiles, imageFiles;
static JsonDocument doc;  // kept between load() and save() so unknown keys survive

static const char *CONFIG = "/config.json";
static const char *CONFIG_TMP = "/config.tmp";

static String lower(String s) { s.toLowerCase(); return s; }
static String baseName(const String &file) { int d = file.lastIndexOf('.'); return d > 0 ? file.substring(0, d) : file; }

// file name (no dir) by base name, for the given extensions
static std::map<String, String> scan(const char *dir, std::initializer_list<const char *> exts) {
  std::map<String, String> m;
  File root = SD.open(dir);
  if (!root) return m;
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    String n = f.name();
    if (!f.isDirectory() && !n.startsWith(".")) {
      String l = lower(n);
      for (const char *e : exts)
        if (l.endsWith(e)) { m[baseName(n)] = n; break; }
    }
    f.close();
  }
  root.close();
  return m;
}

String labelFromId(const String &id) {
  String s = id;
  int u = s.indexOf('_');
  if (u >= 0 && u <= 5) s = s.substring(u + 1);  // drop "NNNN_"
  s.replace('_', ' ');
  if (s.length()) s.setCharAt(0, toupper(s[0]));
  return s;
}

static const char *const RETRIG[] = {"restart", "finish", "stop"};
static const char *const SHAPES[] = {"square", "round", "circle", "arcade"};
static const char *const FXS[] = {"glow", "press", "bounce", "wobble", "ripple", "confetti"};

static int pick(const char *v, const char *const *names, int n, int def) {
  if (!v) return def;
  for (int i = 0; i < n; i++) if (!strcmp(v, names[i])) return i;
  return def;
}

// partial update: only keys present in o change (web UI sends single settings)
static void readSettings(JsonObjectConst o) {
  if (o["volume"].is<int>()) S.volume = constrain(o["volume"].as<int>(), 0, 100);
  if (o["grid"].is<const char *>()) {
    int c = 0, r = 0;
    if (sscanf(o["grid"].as<const char *>(), "%dx%d", &c, &r) == 2 &&
        ((c == 3 && r == 2) || (c == 4 && r == 3) || (c == 5 && r == 3) || (c == 6 && r == 4))) {
      S.cols = c; S.rows = r;
    }
  }
  if (o["retrigger"].is<const char *>()) S.retrigger = (Retrigger)pick(o["retrigger"], RETRIG, 3, 0);
  if (o["fade"].is<bool>()) S.fade = o["fade"];
  if (o["brightness"].is<int>()) S.brightness = constrain(o["brightness"].as<int>(), 5, 100);
  if (o["lang"].is<const char *>()) S.lang = strcmp(o["lang"], "en") ? "de" : "en";
  if (o["gif"].is<bool>()) S.gif = o["gif"];
  if (o["anim"].is<bool>()) S.anim = o["anim"];
  if (o["labels"].is<bool>()) S.labels = o["labels"];
  if (o["fit"].is<const char *>()) S.cover = strcmp(o["fit"], "contain") != 0;
  if (o["shape"].is<const char *>()) S.shape = pick(o["shape"], SHAPES, 4, SHAPE_ROUND);
  if (o["frame"].is<bool>()) S.frame = o["frame"];
  if (o["design"].is<const char *>()) S.light = strcmp(o["design"], "light") == 0;
  if (o["accent"].is<const char *>()) {
    const char *acc = o["accent"];
    if (acc[0] == '#' && strlen(acc) == 7) S.accent = strtoul(acc + 1, nullptr, 16);
  }
  if (o["screensaver"].is<int>()) S.saverMin = o["screensaver"];
  if (o["pack"].is<const char *>()) S.pack = o["pack"].as<const char *>();
  if (o["pagecolor"].is<bool>()) S.pageColor = o["pagecolor"];
  if (o["imageborder"].is<bool>()) S.imageBorder = o["imageborder"];
  if (o["press"].is<const char *>()) S.pressFx = pick(o["press"], FXS, FX_COUNT, FX_GLOW);
  if (o["progress"].is<const char *>()) S.ring = strcmp(o["progress"], "ring") == 0;
  if (o["eq"].is<bool>()) S.eq = o["eq"];
  if (o["idle"].is<bool>()) S.idleGags = o["idle"];
  if (o["rotate"].is<int>()) S.flip = o["rotate"].as<int>() == 180;
  if (o["apoff"].is<int>()) S.apOffMin = constrain(o["apoff"].as<int>(), 1, 120);
  if (o["wifipass"].is<const char *>() && strlen(o["wifipass"]) >= 8) S.wifiPass = o["wifipass"].as<const char *>();
}

static void writeSettings(JsonObject o) {
  o["volume"] = S.volume;
  o["grid"] = String(S.cols) + "x" + String(S.rows);
  o["retrigger"] = RETRIG[(int)S.retrigger];
  o["fade"] = S.fade;
  o["brightness"] = S.brightness;
  o["lang"] = S.lang;
  o["gif"] = S.gif;
  o["anim"] = S.anim;
  o["labels"] = S.labels;
  o["fit"] = S.cover ? "cover" : "contain";
  o["shape"] = SHAPES[S.shape % 4];
  o["frame"] = S.frame;
  o["design"] = S.light ? "light" : "dark";
  char acc[8];
  snprintf(acc, sizeof acc, "#%06lx", (unsigned long)(S.accent & 0xffffff));
  o["accent"] = acc;
  o["screensaver"] = S.saverMin;
  o["pack"] = S.pack;
  o["pagecolor"] = S.pageColor;
  o["imageborder"] = S.imageBorder;
  o["press"] = FXS[S.pressFx % FX_COUNT];
  o["progress"] = S.ring ? "ring" : "bar";
  o["eq"] = S.eq;
  o["idle"] = S.idleGags;
  o["rotate"] = S.flip ? 180 : 0;
  o["apoff"] = S.apOffMin;
  if (S.wifiPass.length()) o["wifipass"] = S.wifiPass;
}

static String findFile(const std::vector<String> &list, const String &name) {
  for (auto &f : list) if (f.equalsIgnoreCase(name)) return f;
  return "";
}

void resolve(Button &b) {
  b.sound = b.image = b.gifBase = "";
  String sf = b.soundFile.length() ? findFile(soundFiles, b.soundFile) : (sndFiles.count(b.id) ? sndFiles[b.id] : "");
  if (sf.length()) b.sound = "/sounds/" + sf;
  String ib = b.id;  // base name for the image: explicit file or the button id
  if (b.imageFile.length()) {
    String f = findFile(imageFiles, b.imageFile);
    ib = baseName(b.imageFile);
    if (f.length() && !lower(f).endsWith(".gif")) b.image = "S:images/" + f;
  } else if (imgFiles.count(ib)) b.image = "S:images/" + imgFiles[ib];
  if (!b.image.length() && imgFiles.count(ib)) b.image = "S:images/" + imgFiles[ib];  // still image next to a chosen GIF
  if (gifFiles.count(ib)) b.gifBase = gifFiles[ib];
}

Button makeButton(const String &id) {
  Button b;
  b.id = id;
  b.label = labelFromId(id);
  resolve(b);
  return b;
}

static void scanAll() {
  sndFiles = scan("/sounds", {".mp3", ".wav", ".m4a", ".aac", ".ogg", ".flac", ".opus"});
  imgFiles = scan("/images", {".png", ".jpg", ".jpeg"});
  gifFiles = scan("/images", {".gif"});
  soundFiles.clear();
  imageFiles.clear();
  for (auto &kv : sndFiles) soundFiles.push_back(kv.second);
  for (auto &kv : imgFiles) imageFiles.push_back(kv.second);
  for (auto &kv : gifFiles) imageFiles.push_back(kv.second);
  std::sort(imageFiles.begin(), imageFiles.end());
  counts = {(int)sndFiles.size(), (int)imgFiles.size(), (int)gifFiles.size()};
}

static void findNew() {
  newSounds.clear();
  for (auto &kv : sndFiles) {
    bool known = false;
    for (auto &b : buttons) if (b.id == kv.first || b.sound == "/sounds/" + kv.second) { known = true; break; }
    if (!known) newSounds.push_back(kv.first);
  }
}

static void readButton(Button &b, JsonObjectConst o) {
  String l = o["label"] | "";
  if (l.length()) { b.label = l; b.customLabel = true; }
  b.db = constrain((int)(o["db"] | 0), -12, 6);
  b.rate = constrain((int)(o["rate"] | 100), 50, 200);
  b.trimS = b.trimE = 0;
  if (o["trim"].is<JsonArrayConst>() && o["trim"].size() == 2) { b.trimS = o["trim"][0]; b.trimE = o["trim"][1]; }
  b.chain.clear();
  for (JsonVariantConst c : o["chain"].as<JsonArrayConst>()) if (c.is<const char *>() && b.chain.size() < 3) b.chain.push_back(c.as<const char *>());
  b.soundFile = o["sound"] | "";
  b.imageFile = o["image"] | "";
}

bool load() {
  uint32_t t0 = millis();
  scanAll();
  bool firstBoot = !SD.exists(CONFIG);

  bool dirty = false;
  doc.clear();
  File f = SD.open(CONFIG);
  if (f) {
    DeserializationError e = deserializeJson(doc, f);
    f.close();
    if (e) {
      Serial.printf("[cfg] %s invalid (%s) -> renamed to /config.bad.json, starting fresh\n", CONFIG, e.c_str());
      SD.remove("/config.bad.json");
      SD.rename(CONFIG, "/config.bad.json");
      doc.clear();
    }
  }
  if (doc.isNull() || !doc.is<JsonObject>()) { doc.to<JsonObject>(); dirty = true; }
  if (!doc["schema"].is<int>()) { doc["schema"] = CONFIG_SCHEMA; dirty = true; }
  if (!doc["settings"].is<JsonObject>()) { doc["settings"].to<JsonObject>(); dirty = true; }
  if (!doc["buttons"].is<JsonArray>()) { doc["buttons"].to<JsonArray>(); dirty = true; }
  S = Settings();
  readSettings(doc["settings"]);
  pages.clear();
  for (JsonVariant p : doc["pages"].as<JsonArray>()) pages.push_back(p.as<const char *>() ? p.as<const char *>() : "");

  // order from config; sound files not in it are offered at boot (ADR-014), first boot adds all (ADR-032)
  JsonArray arr = doc["buttons"];
  buttons.clear();
  for (JsonObject o : arr) {
    String id = o["id"] | "";
    if (!id.length()) continue;
    Button b;
    b.id = id;
    b.label = labelFromId(id);
    readButton(b, o);
    resolve(b);
    buttons.push_back(b);
  }
  findNew();
  if (firstBoot && newSounds.size()) { addNewSounds(); dirty = true; }
  Serial.printf("[cfg] %d buttons (%d sounds, %d images, %d GIFs on card), %d with missing files, %d new, %u ms\n",
                (int)buttons.size(), counts.sounds, counts.images, counts.gifs, missingCount(), (int)newSounds.size(),
                millis() - t0);
  if (dirty) save();
  return true;
}

void rescan() {
  scanAll();
  for (auto &b : buttons) resolve(b);
  findNew();
  Serial.printf("[cfg] rescan: %d sounds, %d images, %d GIFs, %d missing, %d new\n", counts.sounds, counts.images,
                counts.gifs, missingCount(), (int)newSounds.size());
}

bool save() {
  JsonObject so = doc["settings"].is<JsonObject>() ? doc["settings"].as<JsonObject>() : doc["settings"].to<JsonObject>();
  writeSettings(so);  // existing object is updated in place, so unknown settings keys stay
  JsonArray arr = doc["buttons"];
  // keep each entry's unknown keys: reorder by id instead of rebuilding
  JsonDocument old;
  old.set(arr);
  arr.clear();
  for (auto &b : buttons) {
    JsonObject o = arr.add<JsonObject>();
    for (JsonObject p : old.as<JsonArray>())
      if (b.id == (p["id"] | "")) { o.set(p); break; }
    o["id"] = b.id;
    if (b.db) o["db"] = b.db; else o.remove("db");
    if (b.customLabel) o["label"] = b.label; else o.remove("label");
    if (b.rate != 100) o["rate"] = b.rate; else o.remove("rate");
    if (b.trimE > b.trimS) {
      JsonArray t = o["trim"].to<JsonArray>();
      t.add(roundf(b.trimS * 100) / 100); t.add(roundf(b.trimE * 100) / 100);
    } else o.remove("trim");
    if (b.chain.size()) { JsonArray c = o["chain"].to<JsonArray>(); for (auto &x : b.chain) c.add(x); }
    else o.remove("chain");
    if (b.soundFile.length()) o["sound"] = b.soundFile; else o.remove("sound");
    if (b.imageFile.length()) o["image"] = b.imageFile; else o.remove("image");
  }
  while (pages.size() && !pages.back().length()) pages.pop_back();
  if (pages.size()) { JsonArray pa = doc["pages"].to<JsonArray>(); for (auto &p : pages) pa.add(p); }
  else doc.remove("pages");
  doc["schema"] = CONFIG_SCHEMA;
  File f = SD.open(CONFIG_TMP, FILE_WRITE);
  if (!f) { Serial.println("[cfg] save FAILED (open)"); return false; }
  size_t n = serializeJsonPretty(doc, f);
  f.close();
  SD.remove(CONFIG);  // FAT rename does not overwrite
  bool ok = n > 0 && SD.rename(CONFIG_TMP, CONFIG);
  Serial.printf("[cfg] saved %u bytes %s\n", (unsigned)n, ok ? "ok" : "FAILED");
  return ok;
}

int indexOf(const String &id) {
  for (int i = 0; i < (int)buttons.size(); i++) if (buttons[i].id == id) return i;
  return -1;
}

String pageName(int p) { return p >= 0 && p < (int)pages.size() ? pages[p] : String(); }

void resetSettings() {
  String pass = S.wifiPass;
  bool flip = S.flip;
  S = Settings();
  S.wifiPass = pass;  // keep the hotspot password (phones remember it)
  S.flip = flip;      // mounting orientation is not a preference
  doc["settings"].to<JsonObject>();
  Serial.println("[cfg] settings reset to defaults");
}

static bool copyFile(const char *from, const char *to) {
  File in = SD.open(from);
  if (!in) return false;
  String tmp = String(to) + ".tmp";
  File out = SD.open(tmp, FILE_WRITE);
  if (!out) { in.close(); return false; }
  uint8_t buf[512];
  bool ok = true;
  while (in.available()) {
    int n = in.read(buf, sizeof buf);
    if (n <= 0 || out.write(buf, n) != (size_t)n) { ok = false; break; }
  }
  in.close();
  out.close();
  SD.remove(to);
  return ok && SD.rename(tmp, to);
}

bool backup() {
  SD.mkdir("/backup");
  bool ok = save() && copyFile(CONFIG, "/backup/config.json");
  Serial.printf("[cfg] backup %s\n", ok ? "ok" : "FAILED");
  return ok;
}

bool hasBackup() { return SD.exists("/backup/config.json"); }

bool restore() {
  bool ok = hasBackup() && copyFile("/backup/config.json", CONFIG);
  Serial.printf("[cfg] restore %s\n", ok ? "ok" : "FAILED");
  return ok;
}

String settingsJson() {
  JsonDocument d;
  writeSettings(d.to<JsonObject>());
  d.remove("wifipass");
  String s;
  serializeJson(d, s);
  return s;
}

bool applySettingsJson(const char *json, bool &needCache, bool &needTheme) {
  JsonDocument d;
  if (deserializeJson(d, json) || !d.is<JsonObject>()) return false;
  Settings before = S;
  readSettings(d.as<JsonObjectConst>());
  needCache = before.cols != S.cols || before.rows != S.rows || before.cover != S.cover || before.frame != S.frame ||
              before.shape != S.shape || before.light != S.light || before.pack != S.pack ||
              (S.frame && before.labels != S.labels);
  needTheme = before.light != S.light || before.accent != S.accent || before.pack != S.pack || before.lang != S.lang;
  return true;
}

String gifPath(const Button &b) {
  if (!b.gifBase.length() || !S.gif || !S.anim) return "";
  String p;
  if (S.cols == 4 && S.rows == 3) p = "/images/" + b.gifBase;               // 190x149
  else if (S.cols == 5 && S.rows == 3) p = "/images/gif/150x149/" + b.gifBase;
  else if (S.cols == 6 && S.rows == 4) p = "/images/gif/124x110/" + b.gifBase;
  else return "";                                                            // 3x2: static only (ADR-030)
  if (!SD.exists(p)) { Serial.printf("[cfg] GIF variant missing: %s\n", p.c_str()); return ""; }
  return "S:" + p.substring(1);
}

void addNewSounds() {
  for (auto &id : newSounds) buttons.push_back(makeButton(id));
  Serial.printf("[cfg] %d new sound(s) added\n", (int)newSounds.size());
  newSounds.clear();
}

void move(int from, int to) {
  int n = buttons.size();
  if (from < 0 || from >= n || to < 0 || to >= n || from == to) return;
  Button b = buttons[from];
  buttons.erase(buttons.begin() + from);
  buttons.insert(buttons.begin() + to, b);
}

void setLabel(Button &b, const String &label) {
  String l = label;
  l.trim();
  b.customLabel = l.length() > 0;
  b.label = b.customLabel ? l : labelFromId(b.id);
}

uint8_t volumeFor(const Button &b, int db) {
  float v = S.volume * powf(10.0f, db / 20.0f);
  return (uint8_t)constrain((int)lroundf(v), 0, 100);
}

int missingCount() {
  int n = 0;
  for (auto &b : buttons) if (!b.sound.length() || (!b.image.length() && !b.gifBase.length())) n++;
  return n;
}

}  // namespace cfg
