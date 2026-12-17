# Soundboard v2

A touch soundboard on a 5" ESP32-S3 display: the screen is split into buttons, each with an image (PNG/JPG or animated GIF) and a sound from the SD card. Tap = play. Bring your own sounds and images; managing them works from any phone or PC browser through the device's own WiFi hotspot.

## Features
- 4 grid sizes (3×2, 4×3, 5×3, 6×4), several pages (swipe), only the playing button animates its GIF
- Settings on the device: brightness, volume, dark/light design, accent colour, theme packs (also as JSON files on the card), button shapes (square, rounded, round, arcade), press effects, progress bar or ring, equalizer bars, screensaver, screen rotation 180°, German/English UI
- Button editor on the device (name, volume, speed, sound/image file) and sort mode (hold and drag)
- WiFi hotspot with QR codes and a built-in web UI: new-button wizard, crop images, trim sounds, loudness matching, GIF resizing, sound chains, file manager, statistics, ZIP backup/restore — all processing runs in the browser, no internet needed
- Press statistics, device-side backup/restore/factory reset

## Hardware
- Freenove FNK0115Q 5.0" ESP32-S3 display (800×480 RGB IPS, GT911 capacitive touch, NS4168 I2S amplifier, microSD), ESP32-S3-WROOM-1 N16R8
- A small 4 Ω speaker on the speaker connector, microSD card (FAT32), 5 V via USB-C
- Optional 3D-printed case: `3D/` (SketchUp source, 3MF, STL). The board sits upside down in it — turn on *Settings → General → Rotate screen*.

## Build and flash
Needs [arduino-cli](https://arduino.github.io/arduino-cli/) with the ESP32 core **3.2.0**, git, Python 3 (only for the web UI build and helper tools). Commands are PowerShell (Windows); the port is an example.

```powershell
arduino-cli core install esp32:esp32@3.2.0
.\tools\setup_libs.ps1                      # fetch the pinned libraries into firmware\libraries and apply firmware\patches
$fq='esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,FlashMode=qio,PartitionScheme=app3M_fat9M_16MB'
arduino-cli compile -u -p COM8 -b $fq --libraries firmware\libraries firmware\soundboard
```
- OPI PSRAM is mandatory for the RGB display.
- After editing `firmware/webui/index.html` run `py -I tools\build_webui.py` (regenerates `firmware/soundboard/webui_gz.h`).
- The web UI can be tried without the device: `py -I tools\webui_mock.py`, then open http://localhost:8765 (uses files from a local `SD/` folder).

## SD card layout
The repository contains **no** sounds or images. Put your own files on the card:

```
/sounds/NNNN_name.mp3            # also WAV, M4A/AAC, OGG, FLAC, Opus
/images/NNNN_name.png            # or .jpg; ideally 240×240
/images/NNNN_name.gif            # optional animation, 190×149 (4×3 grid)
/images/gif/150x149/NNNN_name.gif   # 5×3 grid
/images/gif/124x110/NNNN_name.gif   # 6×4 grid
/themes/*.json                   # optional theme packs
```
Sound and image are paired by the same base name. `/config.json`, `/stats.json`, `/cache/` and `/backup/` are created by the firmware. The easiest way to add buttons is the web UI wizard (it creates all GIF sizes). `tools/` also has PowerShell/ffmpeg scripts for batch conversion.

## Documentation
- `docs/DECISIONS.md` — architecture decision records (why things are the way they are)
- `docs/KNOWN-ISSUES.md` — known problems and workarounds
- `docs/mockup.html`, `docs/webui.html`, `docs/layouts.html` — clickable UI mockups (German UI texts; images load from a local `SD/` folder)
- `CLAUDE.md` — working notes for the AI assistant used in this project (build commands, status)

## Licence
GPL-3.0-or-later, see `LICENSE` — this covers the firmware, web UI, tools, documentation and the 3D case. The licence is required anyway because the firmware links the GPL-3.0 library ESP32-audioI2S.
Third-party components and their licences: `THIRD_PARTY.md`.
