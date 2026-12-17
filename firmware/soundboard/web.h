// WiFi upload (ADR-019/026/033): own hotspot + HTTP server with JSON API and the embedded web UI.
// The server runs in its own task; every access to cfg/LVGL state takes the UI lock that loop() also holds,
// and LVGL work (rebuilds, playing) is handed to loop() via pending flags (web::applyPending()).
#pragma once
#include <Arduino.h>

namespace web {
void initLock();
void lock();
void unlock();

bool start();          // hotspot + server; false if WiFi failed
void stop();
bool active();
String ssid();
String password();     // generated on first start, stored in config.json
void newPassword();    // "Neu" in the settings (takes effect at the next start)
const char *url();
int clients();
void tick();           // loop(): auto-off after S.apOffMin without requests
void applyPending();   // loop(), under the lock: rebuild/refresh/play requested by the web UI
extern volatile bool stoppedByTimeout;  // set when the auto-off stopped the hotspot (UI shows the rescan)
}
