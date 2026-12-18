# Soundboard v2

Touch soundboard on a 5" display: screen split into tiles, each tile has an image and a sound from the SD card. Tap = play (tap again while playing = restart). Bottom-right tile is reserved for settings (gear icon).

## Hardware
Freenove FNK0115Q (5.0" IPS). Vendor repo: `referenz/FNK0115/Freenove_ESP32_S3_Display_FNK0115-main/` (tutorial `C_Tutorial.pdf`) — schematic `Schematic/5.0inch_ESP32-S3_IPS.pdf`, examples `Sketches/` (set `#define FNK0115Q_5_0_IPS` in `TFT_Config.h`).
- ESP32-S3-WROOM-1 **N16R8** (verified 2026-12-10 with `esptool flash-id`): ESP32-S3 rev v0.2, 16 MB quad flash, 8 MB embedded PSRAM (AP_3v3, octal). Schematic symbol "N8R2" is wrong.
- Display: 800x480, **16-bit RGB parallel** (not SPI), driven by Arduino_GFX `Arduino_ESP32RGBPanel`
- Touch: GT911 capacitive on I2C; **use polling (INT = -1)** because IO18 is also I2S LRCLK
- Audio: NS4168 I2S mono class-D amp, 2.5 W @ 5 V/4 Ω; CTRL fixed by resistor divider (no software shutdown)
- SD: SPI mode, 40 MHz in vendor examples
- USB-C → CH340C (serial/flash only, **no native USB**)
- No battery circuit on the board; power = 5 V via USB-C

| Function | GPIO |
|---|---|
| RGB data R0–R4 / G0–G5 / B0–B4 | 45,48,47,21,14 / 5,6,7,15,16,4 / 8,3,46,9,1 |
| DE / VSYNC / HSYNC / PCLK | 40 / 41 / 39 / 42 |
| Backlight (PWM via SY7200 boost) | 2 |
| Touch SDA / SCL / RST / INT | 19 / 20 / 38 / 18 (shared, don't use) |
| SD CS / MOSI / SCK / MISO | 10 / 11 / 12 / 13 |
| I2S BCLK / LRCLK / SDATA | 0 (= BOOT button) / 18 / 17 |
| UART0 TX / RX (CH340, header P1) | 43 / 44 |

Headers: P3 "SPI" (IO19, IO11–13), P4 "UART1/USB" (IO17–20), P5/P6 (3V3, IO17, IO18), P2 touch FPC (3V3, IO19/20 I2C, IO18, IO38), P7 speaker. No unused GPIOs left; see `docs/KNOWN-ISSUES.md`.

Vendor libraries (`Libraries/`): ESP32-audioI2S 3.0.13, GFX Library for Arduino 1.6.5, lvgl 9.5.0, TAMC_GT911 1.0.2, TJpg_Decoder 1.1.0, WiFiManager 2.0.17.

## Stack
- Arduino framework via `arduino-cli` 1.6.0, core `esp32:esp32@3.2.0` (pinned, vendor-tested; ADR-027); LVGL 9 for UI planned

## Build / flash / run
```powershell
.\tools\setup_libs.ps1   # once after clone: pinned libraries -> firmware\libraries + firmware\patches (ADR-039)
$fq='esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,FlashMode=qio,PartitionScheme=app3M_fat9M_16MB'
arduino-cli compile -u -p COM8 -b $fq --libraries firmware\libraries firmware\soundboard
.\tools\serial_run.ps1 -Baud 921600 -Lines -Steps 'tap 84 82@12','shot@3' -Out $PWD\logs\run.log   # drive the firmware over serial (absolute -Out path)
py -I tools\dump_to_png.py logs\run.log   # framebuffer dumps (`shot`, `dump`) -> PNG
```
- OPI PSRAM is mandatory — without it the RGB display does not work (vendor tutorial).
- Read chip info: `E:\AI\Tools\esptool\esptool-windows-amd64\esptool.exe --port COM8 flash-id`

## Project layout
- `referenz/` — vendor product page, vendor repo zip + extracted `FNK0115/` (reference only)
- `referenz/SD_v1/` — original SD card content from v1 (keep unchanged): `Sounds/0001–0028.mp3`, `Bilder/_bilders.png` (one 7x4 sprite sheet, 240x240 per cell, cell order = sound number), `_Zuordnung.xlsx` (number → sound/image description)
- `docs/mockup.html` — clickable UI mockup: 5x3 board + full settings menu incl. WiFi upload, themes, animations, statistics (ADR-006 to ADR-022), real images/sounds from `../SD/` (published: https://claude.ai/artifact/3hMFe6Kta41FGKVy5wJ79H)
- `docs/layouts.html` — grid variant comparison with real images/sounds; local preview reads `../SD/` (published: https://claude.ai/artifact/Gx9qVqJm7yYxY3AUdo6VwG)
- `docs/webui.html` — clickable mockup of the WiFi web UI (ADR-026), phone/PC view; image crop and sound trim run for real in the browser, upload/device/backup simulated (published: https://claude.ai/artifact/1Xm4pCdAZ5GSEVso2kyP6V)
- `3D/` — enclosure (SketchUp `Soundboard.skp`, `Soundboard.3mf`, `Soundboard_Front.stl` / `_Back.stl`; these go into the repo, `.skb`/`.tmp` are ignored); board sits upside down in it (SD slot access) → setting "Bildschirm drehen" on
- `SD/` — SD card content for v2 (copy to card): `images/NNNN_name.png`, `sounds/NNNN_name.mp3` (see ADR-005); GIFs in four grid sizes, `images/NNNN_name.gif` = 190×149 + `images/gif/150x149/`, `images/gif/124x110/` (ADR-029/030, no GIF animation in 3×2, `tools/shrink_gif.ps1`, originals in `referenz/GIF_orig/`)
- `firmware/soundboard/` — the firmware (ADR-031/032): `hw`, `audio_player`, `app_config` (config.json), `image_cache`, `theme`, `ui_board` (play/edit/sort modes), `ui_settings`, `ui_editor`, `i18n` (DE/EN X-macro table), `font_ttf.c` (generated), `web` (hotspot + HTTP API, ADR-034), `stats`, `webui_gz.h` (generated from `firmware/webui/index.html` by `py -I tools\build_webui.py` — rerun after every web UI edit). Serial runs at **921600 baud** (hwtest: 115200). Serial test commands: see header of `soundboard.ino`.
- `firmware/webui/index.html` — the web UI source (ADR-033); test locally with `py -I tools\webui_mock.py` (http://localhost:8765, launch config "webui-mock").
- `firmware/hwtest/` — hardware bring-up sketch (SD, touch, audio, PNG/GIF via LVGL); `firmware/libraries/` = pinned third-party libs, **not in git**, created by `tools/setup_libs.ps1` (build with `--libraries firmware/libraries`); our changes live in `firmware/patches/` (`lvgl.patch`, `ESP32-audioI2S.patch`, `lv_conf.h`; see `.claude/rules/lvgl-patches.md`, `audio-patches.md`)
- `logs/` — serial captures (`tools/serial_log.ps1 -Reset`; port busy while it runs)
- `tools/` — `serial_run.ps1` (drive firmware over serial; `-NoReset` to continue a session), `dump_to_png.py` (framebuffer dump from serial command `dump` → PNG, to check the screen without a camera); conversion scripts (PowerShell): `names.ps1` (number → base name), `split_sprite.ps1`, `normalize_mp3.ps1` (uses portable ffmpeg 9.1 from `E:\AI\Tools\ffmpeg\bin\`, gyan.dev essentials build)

## Conversion
```powershell
.\tools\split_sprite.ps1      # referenz\SD_v1\Bilder\_bilders.png -> SD\images\NNNN_name.png
.\tools\normalize_mp3.ps1 -Loudnorm   # referenz\SD_v1\Sounds\NNNN.mp3 -> SD\sounds\NNNN_name.mp3, EBU R128 (always -Loudnorm, ADR-024)
```

## Status
- Phase: firmware milestone 3 (firmware v0.3.2, config schema 1) — feature-complete per ADR-022/026: WiFi hotspot + embedded web UI (ADR-033/034), speed/chain/trim (ADR-035), theme packs, shapes, press effects, ring, EQ, idle gags (ADR-036), statistics, shrink images, backup/restore/factory reset (ADR-037), screen rotation 180° for the upside-down mounting in the case (ADR-038), screensaver ~1 % + sound buttons play on the waking touch (ADR-040). Not built (user decision pending): battery, microphone (ADR-017/018). ADR-001 to ADR-040.
- Version counters: "firmware vX.Y.Z" = `FW_VERSION` in `firmware/soundboard/board_config.h`; "config schema N" = `"schema"` in `/config.json` (ADR-031).
- Verified on board (2026-12-10): esptool chip info, vendor TFT test shows the test image; own `firmware/hwtest`: SD (40 MHz, ~1.7 MB/s), GT911 touch at 0x5D (polling, mapping correct), MP3 via I2S from SD (start 15–60 ms after tap), PNG grid via LVGL. GIFs (ADR-028/029/030): only the playing button animates; pre-shrunk 190/150/124 px variants play at full rate (25-fps GIF: 22–25 fps), first frame 80–290 ms after tap; unshrunk or 256 px GIFs too slow (KNOWN-ISSUES). SD sometimes initialises at 20 MHz after a card swap (same read speed).
- Verified: SD content v2 in `SD/` (28 PNG 240x240, 28 MP3 CBR 128k mono loudness-normalized, 11 animated GIFs added by user); mockups published.
- Firmware v0.1.0 verified by serial-driven test (2026-12-11, `logs/fw01_m1.log`, `fw02_cache.log`): config.json created, 28 buttons/2 pages, tap = sound + GIF (first frame ~60 ms), restart on re-tap, swipe, all 4 grids, gear → settings → back, boot 1.4 s with SD image cache.
- GIF on the firmware board verified by framebuffer dump (2026-12-11, after the Turbo draw fix, KNOWN-ISSUES); user confirmed GIFs on the device.
- Firmware v0.2.0 verified by serial test + full-screen dumps (2026-12-11, `logs/fw05`–`fw11`): all settings sections, live brightness/volume, design light/dark, accent, language EN/DE, labels/frame (cache rebuild ~9 s first time, ~1.3 s from SD cache), edit mode + editor + QWERTZ keyboard with umlauts, sort incl. across pages, new-sound dialog, screensaver dim/wake (first touch swallowed); internal RAM stable at ~126 KB free; GIF fps unchanged (`serial19`).
- Firmware v0.3.0 verified by serial test + dumps (2026-12-11, `logs/fw13`–`fw39`): hotspot up with QR codes, chain (3 parts) + rate 150 % + trim, EQ levels, all 5 packs × 4 shapes, round shapes with transparent corners, ripple/bounce/glow, device backup → restore (restart) → factory reset, shrink (0 changed / 11 GIFs skipped); internal RAM 118 KB free (60 KB with WiFi). Web UI tested in the browser against `tools/webui_mock.py` only (GIF codec lossless round trip, wizard, editor, sort, ZIP).
- Screensaver ~1 % confirmed by the user on the device (2026-12-18): visible, no flicker; waking tap on a sound button plays, gear only wakes (serial test `logs/fw48`).
- Rotation 180° verified by dumps (2026-12-13, `logs/fw43`, `fw46`): panel content turned incl. playing GIF, setting survives reboot; real-finger touch mapping when rotated untested.
- Unverified: web UI against the real device over WiFi (this PC must not join the hotspot without the user) — user check; feel on the real screen (drag by finger, keyboard, effects) — user check; mic on IO43.
- This PC: Python 3.15 via `py` (no pip packages), no node; PowerShell + portable ffmpeg; esptool v5.7.0 at `E:\AI\Tools\esptool\esptool-windows-amd64\esptool.exe`; arduino-cli 1.6.0 with esp32 core 3.2.0. Board on COM8 or COM5 (CH340, port changes with the USB socket — check `[System.IO.Ports.SerialPort]::GetPortNames()`, pass `-Port` to `serial_run.ps1`).

## Rules
- **Public repo** https://github.com/araymbox/soundboard (GPL-3.0, ADR-039): everything committed is English; never commit `SD/` content, `referenz/`, logs, MAC address, WiFi password or other personal data. Licences of new third-party parts go into `THIRD_PARTY.md`.
- Read `docs/DECISIONS.md` before any architectural change; record new decisions there as ADRs.
- Known problems and workarounds: `docs/KNOWN-ISSUES.md`.
- Code and code comments in English.
- Unpack archives with `tar -xf <zip> -C <dir>` (Windows built-in), never `Expand-Archive` (far too slow on large zips like LVGL; user hit this in several projects).

@docs/OPEN-QUESTIONS.md
