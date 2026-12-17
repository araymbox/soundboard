# Known Issues

## SD card writes while running (WiFi upload, ADR-019)
Uploads, "Alle Bilder verkleinern" and mic recordings write while playback may read. Never overwrite in place: write to a temp file, then rename. Re-scan `/sounds`, `/images` and reload `/config.json` after a write batch. Only one writer at a time (web UI vs. device UI).

## v1 SD content quirks (`referenz/SD_v1/`)
- `Sounds/0004.MP3` has an uppercase extension — match file extensions case-insensitively.
- `Sounds/0012.mp3` has ~10 KB of non-audio data at the end ("Header missing" from ffmpeg). Real audio is 3.16 s; the converted file is complete. Firmware decoder must skip/stop on invalid frames instead of failing.
- Sample rates differ per file (22.05 / 44.1 / 48 kHz) — reconfigure I2S per file or resample.
- Images exist only as one sprite sheet (`Bilder/_bilders.png`, 1680x960, 7x4 cells of 240x240). Split with `tools/split_sprite.ps1` into `SD/images/`. (Cell 11 yawning emoji = "boredom / crickets chirping" — intended.)

## Product listing is partly wrong
The Amazon listing says "4-wire SPI" display — the schematic shows 16-bit RGB parallel. Trust the vendor schematic in `referenz/FNK0115/` over the listing. Still unverified: flash/PSRAM size (see below).

## Hardware constraints (from `referenz/FNK0115/.../Schematic/5.0inch_ESP32-S3_IPS.pdf`)
- **No native USB available:** USB-C goes to the CH340C. Native USB pins IO19/IO20 are broken out on header P4 ("USB"), but they are the GT911 touch I2C bus with 4.7 kΩ pull-ups to 3.3 V. USB mass storage would require removing the pull-ups and disconnecting touch → not practical.
- **IO18 is shared** between I2S LRCLK and touch INT (R16 = 0 Ω). Run the GT911 in polling mode (`TOUCH_GT911_INT -1`), as Freenove's own `Sketch_16.1_LVGL_Music` does for the 5" IPS.
- **IO0 = BOOT button = I2S BCLK.** Must be high at reset; nothing may pull it low during boot.
- **No free GPIOs.** Extensions only via the shared I2C bus (IO19/IO20, GT911 at 0x5D/0x14) or by repurposing UART0 TX (IO43, header P1) after boot (loses serial log output).
- **Amplifier cannot be switched off by software** (CTRL fixed via R4/R5 divider) → ~13 mA idle draw (NS4168 datasheet), relevant on battery.
- ~~**Module marking unclear:** schematic says N8R2, listing says 8 MB PSRAM.~~ Closed 2026-12-10: `esptool flash-id` on the real board shows 16 MB flash + embedded 8 MB PSRAM (N16R8); the schematic symbol is wrong.

## GIF playback (hwtest 2026-12-10, LVGL 9.5 `lv_gif`, AnimatedGIF decoder)
- **Max GIF width 480 px** (`MAX_WIDTH` in `lvgl/src/libs/gif/AnimatedGIF.h`): wider GIFs fail with `GIF_TOO_WIDE` and the tile stays black. Affects 0002, 0015, 0018, 0020, 0027.
- **Unshrunk GIFs are too slow:** one 480×480 GIF scaled to ~420 px runs at ~4.5 fps (loop 230 ms); four GIFs scaled into 150 px tiles at ~1.5 fps total, loop 600–700 ms (touch feels laggy; audio still fine, it runs in its own task). Downscaling at draw time is nearest-neighbour → pixelated.
- **Slow open:** `lv_gif_set_src` reads the whole file (frame count) — 1 s (745 KB) to 7 s (4.8 MB) at ~1.7 MB/s SD read.
- **`lv_gif_get_size()`** puts a ~20 KB `GIFIMAGE` on the stack → crashes the default 8 KB Arduino loop task. Read width/height from the GIF header (bytes 6–9) instead.
- **Pre-shrunk GIFs (150×149, `tools/shrink_gif.ps1`), 11 GIFs on one 5×3 page** — total GIF frames decoded per second (all 11 together):
  | Variant | frames/s | note |
  |---|---|---|
  | rounded tiles (`clip_corner`), from SD | 19 | clip_corner costs ~half the render time |
  | square tiles, from SD | 35 | `-O2` instead of `-Os`: 37 (negligible) |
  | square, from SD, AnimatedGIF Turbo patch | 38.5 | `GIF_playFrame` = 77 % CPU — **invalid: lines were never drawn (see below)** |
  | square, 8 of 11 GIFs from PSRAM, Turbo | 57 | `GIF_playFrame` 68 %, render 30 % — **invalid, same reason** |
  Needed for smooth playback: ~10–15 frames/s per GIF → 110–165/s with 11 GIFs. Fewer GIFs per page scale linearly.
- **ffmpeg transparency → green pixels:** ffmpeg's default `transdiff` writes a green transparent key colour; LVGL's RGB565 GIF path draws it. `shrink_gif.ps1` now encodes without transparency.
- **Internal RAM with many open GIFs:** an LVGL fs driver `cache_size` ≤ 4096 B is allocated in internal RAM (Arduino: ≤ 4 KB stays internal). 11 open GIFs left 12 KB internal free and the heap broke → use `cache_size` > 4 KB (16 KB → PSRAM).
- **Opening 11 GIFs takes ~5.7 s** (frame count = full file scan) — screen looks frozen; needs a loading indicator or lazy start.
- **Only the playing button animates (ADR-028), hwtest screens E/F, 2026-12-10:**
  - A static PNG *under* a playing GIF is redrawn with every GIF frame → only 5–8 fps, first frame 160–340 ms after the tap. **Hide the PNG while the GIF plays** → ~14 fps (GIF nominal 15), first frame 40–290 ms.
  - Open GIF on press: `lv_gif_set_src` 34–71 ms, first frame on screen 80–290 ms.
  - Pre-open all GIFs of the page (paused, hidden): resume 0.1 ms, first frame 40–185 ms; but page build +400 ms, ~130 KB PSRAM and **~5 KB internal RAM per GIF** (11 GIFs: internal free 112 → 58 KB).
  - Sound starts 16–60 ms after the tap in all cases; 25-fps GIFs reach ~14–16 fps.
- **Single GIF per grid size (ADR-029), hwtest screen B, unscaled, 2026-12-10** (`logs/serial15_gif_variants.log`, `serial16_gif256.log`):
  | Variant | 10-fps GIF (0002) | 25-fps GIF (0015/0018) | open |
  |---|---|---|---|
  | 124×110 (6×4) | 10 fps, decode 17 % | 25 fps, decode 40 % | 30–36 ms |
  | 150×149 (5×3) | 10 fps, decode 25 % | 24 fps, decode 60 % | 34–54 ms |
  | 190×149 (4×3) | 10 fps, decode 32 % | 22 fps, decode 70 % | 34–57 ms |
  | 256×228 (3×2) | 10 fps, decode 61 % | **13 fps, decode 78 %; 0018 starves the main loop** (no stats, serial input delayed for seconds → touch would freeze) | 28–74 ms |
  - The 256×228 variant only works for GIFs up to ~10 fps → dropped, 3×2 shows static images only (ADR-030). The firmware must also never let GIF decoding starve touch input (LVGL runs a ready timer again before returning).
- ~~**Turbo patch drew nothing → GIF "pixel mush"**~~ Closed 2026-12-11: AnimatedGIF's `DecodeLZWTurbo()` only calls the draw callback in COOKED mode with a frame buffer; LVGL uses RAW, so the GIF draw buffer stayed uninitialised (noise / stale PSRAM). All Turbo measurements before 2026-12-11 timed decoding without drawing. Fixed by a patch in `lvgl/src/libs/gif/gif.c` (`.claude/rules/lvgl-patches.md`); verified by framebuffer dump (`logs/fw04_gifdump_fixed_1.png`). Re-measured single GIF with drawing (`logs/serial18_gif_drawfix.log`): 25-fps GIFs at 190×149 22 fps, 150×149 24 fps (decode 66 %), 124×110 25 fps; 10/15-fps GIFs at full rate → ADR-029 numbers still hold.
- ~~**Internal RAM exhausted → `abort()` in `fopen()` after leaving the settings**~~ Closed 2026-12-11: LVGL allocated all small objects in internal RAM (96 KB free at boot, less after each screen). LVGL heap now prefers PSRAM (`.claude/rules/lvgl-patches.md`): 126 KB internal free, stable over repeated rebuilds; GIF fps unchanged (`logs/serial19_gif_psramheap.log`).
- **Screen check without a camera:** firmware serial command `dump X Y W H` prints the RGB565 framebuffer region; `py -I tools\dump_to_png.py <log>` turns it into PNGs.
- Workaround direction: see OPEN-QUESTIONS (GIF row).

## Firmware v0.3.0 (milestone 3: WiFi, web UI, themes, statistics)
- **Web UI on the real device untested:** the hotspot starts (`[web] hotspot Soundboard-XXXX up`, QR codes shown), but no phone/PC was connected — joining the hotspot from this PC was blocked by Claude's auto mode (it would add a WLAN profile). The page itself was tested against `tools/webui_mock.py` (wizard incl. GIF variants, editor, sort/order, pages, ZIP, loudness); the firmware handlers were only exercised through the matching serial commands (`set`, `btn`). First real test: user.
- **Trim start only for MP3 and WAV:** the start offset is a byte seek computed from the MP3 frame header / WAV header; for M4A/AAC/OGG/FLAC/Opus the start trim is ignored (end trim works, time-based). VBR MP3: start can be off by a fraction of a second.
- **Unexplained one-off hang (2026-12-11, `logs/fw16_feat.log`):** device stopped responding mid framebuffer dump right after a tap with pack Comic + round + ring + ripple while long serial commands arrived during the dump. Not reproducible in 6 targeted runs (`fw18`–`fw23`). Serial line buffer was 80 chars then (long `set {…}` lines got cut → "bad json"); raised to 400. Watch for freezes on the device.
- **Pack / shape / page colour switch** rebuilds the image cache: ~9–10 s the first time per variant (loading screen), ~1.4 s afterwards from `/cache`. Round shapes use RGB565A8 (+50 % PSRAM, ~1.45 MB for 28 images).
- **WiFi on costs ~60 KB internal RAM** (118 → 59 KB free with hotspot up, `fw40_v030.log`); after "off" 100 KB stay free (~18 KB kept by the WiFi driver until restart). Stable, but less headroom for new features while the hotspot runs.
- **Injected drag in tests is not deterministic:** `drag` over a scrolling settings pane stops at slightly different positions — take a `shot` before tapping (use `serial_run.ps1 -NoReset` for the follow-up run).
