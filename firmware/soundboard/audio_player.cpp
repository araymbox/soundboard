#include "audio_player.h"
#include "board_config.h"
#include <SD.h>
#include <Audio.h>
#include <math.h>

namespace player {

struct PartBuf {
  char path[120];
  uint8_t volume, rate;
  float trimS, trimE;
};
struct Cmd {
  enum Type : uint8_t { PLAY, STOP, VOLUME } type;
  uint8_t volume, n;
  uint32_t seq;
  PartBuf parts[MAX_PARTS];
};

static Audio audio;
static QueueHandle_t queue;
static volatile uint32_t lastSeq = 0;     // last sequence number handed out (UI thread)
static volatile uint32_t runningSeq = 0;  // sequence of the sound currently playing (0 = none)
static volatile uint32_t doneSeq = 0;     // every sequence <= doneSeq has ended, failed or was replaced/stopped
static uint32_t taskSeq = 0;               // highest sequence the task has dequeued
static volatile bool fadeOn = true;
static uint8_t curVol = 0;
static Cmd cur;                            // running chain (task only)
static int curPart = 0;
static uint32_t partStartMs = 0;
static float partDurMs[MAX_PARTS];          // media duration of each part in real time (after rate)
static volatile float chainDoneMs = 0, chainTotalMs = 1;
static volatile uint32_t partStartPub = 0;
static volatile float levelsRaw[5];

// ADR-011: ~100 ms fade-out before a running sound is cut (stop, restart, other button)
static void fadeOut() {
  if (!fadeOn || !runningSeq || !audio.isRunning()) return;
  for (int i = 9; i >= 0; i--) {
    audio.setVolume(curVol * i / 10);
    uint32_t t = millis();
    while (millis() - t < 10) { audio.loop(); vTaskDelay(1); }
  }
}

// bytes per second and start of the audio data, from the file header (MP3 frame header / WAV fmt chunk)
static bool probe(const char *path, uint32_t &bps, uint32_t &dataStart, uint32_t &size) {
  bps = dataStart = size = 0;
  File f = SD.open(path);
  if (!f) return false;
  size = f.size();
  uint8_t h[48];
  int n = f.read(h, sizeof h);
  if (n >= 44 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4)) {
    bps = h[28] | h[29] << 8 | h[30] << 16 | (uint32_t)h[31] << 24;
    dataStart = 44;
  } else if (n >= 10) {
    uint32_t pos = 0;
    if (!memcmp(h, "ID3", 3)) pos = 10 + ((h[6] & 127) << 21 | (h[7] & 127) << 14 | (h[8] & 127) << 7 | (h[9] & 127));
    // find the first frame sync within 4 KB
    uint8_t b[4];
    for (int tries = 0; tries < 4096; tries++, pos++) {
      f.seek(pos);
      if (f.read(b, 4) != 4) break;
      if (b[0] == 0xff && (b[1] & 0xe0) == 0xe0) {
        int ver = (b[1] >> 3) & 3, layer = (b[1] >> 1) & 3, bri = b[2] >> 4;
        static const uint16_t BR1[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
        static const uint16_t BR2[16] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
        if (layer == 1 && bri && bri < 15 && ver != 1) {
          bps = (ver == 3 ? BR1[bri] : BR2[bri]) * 1000 / 8;
          dataStart = pos;
        }
        break;
      }
    }
  }
  f.close();
  return true;
}

static bool startPart() {
  PartBuf &p = cur.parts[curPart];
  uint32_t bps, ds, size;
  if (!probe(p.path, bps, ds, size) || !size) return false;
  float rate = p.rate / 100.0f;
  int32_t startPos = -1;
  if (bps && p.trimS > 0.01f) startPos = ds + (uint32_t)(p.trimS * bps);
  curVol = p.volume;
  audio.setVolume(p.volume);
  audio.setRateFactor(rate);
  if (!audio.connecttoFS(SD, p.path, startPos)) return false;
  partStartMs = millis();
  partStartPub = partStartMs;
  return true;
}

// media duration of a part in ms (real time, after the speed factor); 0 = unknown
static float partDuration(const PartBuf &p) {
  uint32_t bps, ds, size;
  if (!probe(p.path, bps, ds, size) || !bps) return 0;
  float sec = (size - ds) / (float)bps;
  float e = (p.trimE > p.trimS) ? min(p.trimE, sec) : sec;
  float s = min(p.trimS, e);
  return (e - s) * 1000.0f * 100.0f / p.rate;
}

static void endChain(const char *why) {
  Serial.printf("[audio] #%u %s after %u ms\n", runningSeq, why, millis() - partStartMs);
  doneSeq = runningSeq;
  runningSeq = 0;
  for (auto &l : levelsRaw) l = 0;
}

static void task(void *) {
  bool sawRunning = false;
  Cmd c;
  for (;;) {
    while (xQueueReceive(queue, &c, 0) == pdTRUE) {
      if (c.type == Cmd::VOLUME) {
        if (c.seq == runningSeq) { curVol = c.volume; audio.setVolume(curVol); }
        continue;
      }
      fadeOut();
      audio.stopSong();
      runningSeq = 0;
      sawRunning = false;
      for (auto &l : levelsRaw) l = 0;
      if (c.type != Cmd::PLAY) { doneSeq = taskSeq; continue; }
      taskSeq = c.seq;
      doneSeq = c.seq - 1;
      uint32_t t0 = millis();
      cur = c;
      curPart = 0;
      float tot = 0;
      for (int i = 0; i < cur.n; i++) { partDurMs[i] = partDuration(cur.parts[i]); tot += partDurMs[i]; }
      chainTotalMs = max(1.0f, tot);
      chainDoneMs = 0;
      if (startPart()) {
        runningSeq = c.seq;
        Serial.printf("[audio] #%u %s vol %u rate %u%%%s, start after %u ms\n", c.seq, cur.parts[0].path, cur.parts[0].volume,
                      cur.parts[0].rate, cur.n > 1 ? " (chain)" : "", millis() - t0);
      } else {
        Serial.printf("[audio] #%u %s FAILED\n", c.seq, cur.parts[0].path);
        doneSeq = c.seq;
      }
    }
    audio.loop();
    if (runningSeq) {
      bool run = audio.isRunning();
      PartBuf &p = cur.parts[curPart];
      // trim end: real time since the part started vs. its trimmed length (varispeed scales it)
      bool trimEnd = run && p.trimE > p.trimS && partDurMs[curPart] > 0 && millis() - partStartMs >= partDurMs[curPart];
      if (trimEnd) { audio.stopSong(); run = false; sawRunning = true; }
      if (run) sawRunning = true;
      else if (sawRunning || millis() - partStartMs > 500) {  // part ended (or never started)
        chainDoneMs = chainDoneMs + (partDurMs[curPart] ? partDurMs[curPart] : millis() - partStartMs);
        sawRunning = false;
        if (++curPart < cur.n) {
          if (startPart()) {
            Serial.printf("[audio] #%u part %d: %s\n", runningSeq, curPart + 1, cur.parts[curPart].path);
            continue;
          }
          Serial.printf("[audio] #%u part %d FAILED: %s\n", runningSeq, curPart + 1, cur.parts[curPart].path);
        }
        endChain("finished");
      }
    }
    vTaskDelay(1);
  }
}

void begin() {
  queue = xQueueCreate(3, sizeof(Cmd));
  audio.setPinout(I2S_BCLK, I2S_LRCLK, I2S_DOUT);
  audio.setVolumeSteps(100);
  xTaskCreatePinnedToCore(task, "audio", 8192, nullptr, 2, nullptr, 0);
}

uint32_t play(const Part *parts, int n) {
  static Cmd c;  // large: not on the caller's stack
  memset(&c, 0, sizeof c);
  c.type = Cmd::PLAY;
  c.n = constrain(n, 1, MAX_PARTS);
  c.seq = ++lastSeq;
  for (int i = 0; i < c.n; i++) {
    strlcpy(c.parts[i].path, parts[i].path, sizeof c.parts[i].path);
    c.parts[i].volume = min<int>(parts[i].volume, 100);
    c.parts[i].rate = constrain(parts[i].rate, 50, 200);
    c.parts[i].trimS = max(0.0f, parts[i].trimS);
    c.parts[i].trimE = parts[i].trimE;
  }
  xQueueSend(queue, &c, portMAX_DELAY);
  return c.seq;
}

void stop() {
  static Cmd c;
  memset(&c, 0, sizeof c);
  c.type = Cmd::STOP;
  xQueueSend(queue, &c, portMAX_DELAY);
}

void setVolume(uint32_t seq, uint8_t volume) {
  static Cmd c;
  memset(&c, 0, sizeof c);
  c.type = Cmd::VOLUME;
  c.volume = min<int>(volume, 100);
  c.seq = seq;
  xQueueSend(queue, &c, 0);
}

void setFade(bool on) { fadeOn = on; }

bool isActive(uint32_t seq) { return seq && seq > doneSeq; }

float progress(uint32_t seq) {
  if (runningSeq != seq) return 0;
  return min(1.0f, (chainDoneMs + (millis() - partStartPub)) / chainTotalMs);
}

void levels(uint8_t out[5]) {
  for (int i = 0; i < 5; i++) out[i] = (uint8_t)constrain((int)levelsRaw[i], 0, 100);
}

}  // namespace player

// ESP32-audioI2S hook: samples (after volume) before they go to I2S. Cheap 5-band split with one-pole
// low-pass filters for the equalizer bars (ADR-022); the audio itself is not changed.
void audio_process_i2s(int16_t *buf, uint16_t n, uint8_t bits, uint8_t ch, bool *cont) {
  *cont = true;
  if (bits != 16 || !n) return;
  static float lp[4] = {0, 0, 0, 0};
  static const float A[4] = {0.02f, 0.08f, 0.25f, 0.6f};  // ~140 Hz, 600 Hz, 2 kHz, 6 kHz at 44.1 kHz
  float acc[5] = {0, 0, 0, 0, 0};
  for (int i = 0; i < n; i++) {
    float x = ch == 2 ? (buf[2 * i] + buf[2 * i + 1]) * 0.5f : buf[i];
    for (int k = 0; k < 4; k++) lp[k] += A[k] * (x - lp[k]);
    acc[0] += fabsf(lp[0]);
    for (int k = 1; k < 4; k++) acc[k] += fabsf(lp[k] - lp[k - 1]);
    acc[4] += fabsf(x - lp[3]);
  }
  static const float GAIN[5] = {1.0f, 1.3f, 1.8f, 2.5f, 3.5f};  // treble bands carry less energy
  float vol = 100.0f / max<int>(5, player::curVol);  // samples come after the volume: show the sound, not the knob
  for (int k = 0; k < 5; k++) {
    float a = acc[k] / n * GAIN[k] * vol;          // mean amplitude (16-bit scale)
    float v = (20.0f * log10f(a + 1.0f) - 34.0f) * 2.6f;  // ~50 dB..72 dB -> 40..100
    player::levelsRaw[k] = player::levelsRaw[k] * 0.4f + constrain(v, 0.0f, 100.0f) * 0.6f;
  }
}
