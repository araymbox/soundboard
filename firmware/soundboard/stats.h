// Press counts per button (ADR-022 statistics). Kept in RAM, written to /stats.json in batches
// (at most once a minute and when leaving the settings) to spare the SD card.
#pragma once
#include <Arduino.h>
#include <vector>
#include <utility>

namespace stats {
void load();
void count(const String &id);   // one press
uint32_t get(const String &id);
uint32_t total();
String since();                 // date of the first count / last reset as sent by a browser ("" = unknown)
void setDateIfUnknown(const String &isoDate);  // the device has no clock: the web UI tells it the date
std::vector<std::pair<String, uint32_t>> top(int n);  // most pressed (id, count)
void reset();
void tick();                    // call from loop(): saves when dirty and the last save is > 60 s ago
void flush();                   // save now if dirty
String json();                  // {"since":"..","total":N,"counts":{"id":n,...}}
}
