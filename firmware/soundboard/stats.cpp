#include "stats.h"
#include <SD.h>
#include <ArduinoJson.h>
#include <map>
#include <algorithm>

namespace stats {

static std::map<String, uint32_t> counts;
static String sinceDate;
static bool dirty = false;
static uint32_t lastSave = 0;
static const char *FILE_NAME = "/stats.json";

void load() {
  counts.clear();
  File f = SD.open(FILE_NAME);
  if (!f) return;
  JsonDocument d;
  if (!deserializeJson(d, f)) {
    sinceDate = d["since"] | "";
    for (JsonPair kv : d["counts"].as<JsonObject>()) counts[kv.key().c_str()] = kv.value().as<uint32_t>();
  }
  f.close();
  Serial.printf("[stats] %u buttons counted, %u presses\n", (unsigned)counts.size(), (unsigned)total());
}

void count(const String &id) {
  counts[id]++;
  dirty = true;
}

uint32_t get(const String &id) {
  auto it = counts.find(id);
  return it == counts.end() ? 0 : it->second;
}

uint32_t total() {
  uint32_t t = 0;
  for (auto &kv : counts) t += kv.second;
  return t;
}

String since() { return sinceDate; }

void setDateIfUnknown(const String &d) {
  if (!sinceDate.length() && d.length() == 10) { sinceDate = d; dirty = true; }
}

std::vector<std::pair<String, uint32_t>> top(int n) {
  std::vector<std::pair<String, uint32_t>> v(counts.begin(), counts.end());
  std::sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.second > b.second; });
  v.erase(std::remove_if(v.begin(), v.end(), [](auto &x) { return x.second == 0; }), v.end());
  if ((int)v.size() > n) v.resize(n);
  return v;
}

void reset() {
  counts.clear();
  sinceDate = "";
  dirty = true;
  flush();
}

String json() {
  JsonDocument d;
  d["since"] = sinceDate;
  d["total"] = total();
  JsonObject c = d["counts"].to<JsonObject>();
  for (auto &kv : counts) c[kv.first] = kv.second;
  String s;
  serializeJson(d, s);
  return s;
}

void flush() {
  if (!dirty) return;
  File f = SD.open("/stats.tmp", FILE_WRITE);
  if (!f) return;
  String s = json();
  bool ok = f.print(s) == s.length();
  f.close();
  SD.remove(FILE_NAME);
  ok = ok && SD.rename("/stats.tmp", FILE_NAME);
  dirty = !ok;
  lastSave = millis();
  Serial.printf("[stats] saved %s\n", ok ? "ok" : "FAILED");
}

void tick() {
  if (dirty && millis() - lastSave > 60000) flush();
}

}  // namespace stats
