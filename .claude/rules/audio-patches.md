---
paths:
  - "firmware/libraries/ESP32-audioI2S/**"
  - "firmware/soundboard/audio_player.*"
---
# Local patch to ESP32-audioI2S 3.0.13 (`firmware/libraries/ESP32-audioI2S`)

Stored as `firmware/patches/ESP32-audioI2S.patch`, applied by `tools/setup_libs.ps1` (ADR-039). Re-export the patch after any change (diff against the pristine Arduino-index zip in `%LOCALAPPDATA%\Arduino15\staging\libraries\ESP32_audioI2S_master-3.0.13.zip`). Besides our varispeed change it also carries the Freenove board package's newer library state ("3.1.0d": I2S MCLK ×128, AAC ADTS header validation, `setBufsize()` in `Audio.h/.cpp` and `aac_decoder.cpp`) — the firmware was tested with that. Our change (ADR-035, varispeed):

- `src/Audio.h`: public `void setRateFactor(float f){m_rateFactor=f;}` and member `float m_rateFactor = 1.0f;`.
- `src/Audio.cpp`, `reconfigI2S()`: `sample_rate_hz = (uint32_t)(sample_rate_hz * m_rateFactor + 0.5f); /* Soundboard patch: varispeed */` before the I2S clock is configured.

`audio_player.cpp` also defines the library's weak hook `audio_process_i2s()` for the equalizer levels (no library change).
