// Sound playback in its own FreeRTOS task (core 0). One sound at a time (ADR-011).
// The UI thread only posts commands; every play gets a sequence number so the UI can tell
// whether "its" sound is still running. A play request may be a chain of up to 4 parts (ADR-022),
// each with its own volume, speed (varispeed, ADR-033) and trim range.
#pragma once
#include <Arduino.h>

namespace player {
struct Part {
  const char *path;   // "/sounds/x.mp3"
  uint8_t volume;     // 0..100
  uint8_t rate;       // speed in %, 100 = normal (pitch changes with it)
  float trimS, trimE; // seconds, trimE <= trimS = to the end
};
static const int MAX_PARTS = 4;

void begin();                                     // after hw::beginTouch() (IO18 handover)
uint32_t play(const Part *parts, int n);          // returns the play sequence number
inline uint32_t play(const char *path, uint8_t volume) { Part p{path, volume, 100, 0, 0}; return play(&p, 1); }
void stop();
void setVolume(uint32_t seq, uint8_t volume);  // change the volume of a running sound (live slider)
void setFade(bool on);                          // ADR-011 fade-out on stop/restart/switch
bool isActive(uint32_t seq);                      // queued or playing
float progress(uint32_t seq);                     // 0..1 over the whole chain
void levels(uint8_t out[5]);                      // equalizer: 5 band levels 0..100 of the running sound
}
