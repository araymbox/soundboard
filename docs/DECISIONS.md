# Architecture Decision Records

Append-only. Never delete or rewrite; supersede instead.

## ADR-001: Hardware platform Freenove ESP32-S3 CYD 5"

- **Status:** Accepted
- **Date:** 2026-12-09

**Context:** The soundboard needs a touch display large enough for a tile grid, local storage for sounds/images and audio output.

**Decision:** Use the Freenove ESP32 Display ESP32-S3 CYD 5.0" (800x480 IPS, capacitive touch, microSD, speaker port, 8 MB PSRAM).

**Consequences:** UI is designed for 800x480. PSRAM allows caching tile images and short sounds. USB mass storage depends on native USB availability (see open questions).

## ADR-002: UI structure

- **Status:** Accepted (grid size superseded by ADR-006, storage mode superseded by ADR-019)
- **Date:** 2026-12-09

**Context:** Requirements from the user: tile grid, image + sound per tile, settings tile bottom right, retrigger on repeated tap, visual press feedback, settings menu (master volume, tile editing, storage mode, dark/light).

**Decision:** Main screen is a 4x3 grid (11 sound tiles + gear tile bottom right). Tap plays the sound; tapping a playing tile restarts it. Press feedback = tile glow + scale. Settings screen with sidebar: volume, tile editing, storage mode, appearance. Tile editing mode uses a yellow/black hazard look; tapping a tile opens an editor for sound, image, label and per-tile volume offset (dB relative to master). Reference: `docs/mockup.html`.

**Consequences:** Grid size is fixed at 4x3 unless a later ADR adds configurable grids/pages.

## ADR-003: Configuration and file layout on SD card

- **Status:** Superseded by ADR-031
- **Date:** 2026-12-09

**Context:** Tile assignments and settings must survive reboots and should be editable on the PC (via storage mode).

**Decision:** Store all settings in `/config.json` on the SD card. Sounds in `/sounds` (WAV, possibly MP3), images in `/images` (PNG/JPG, pre-scaled to tile size).

**Consequences:** Config is human-editable; firmware must validate it and report missing files. Re-read config and files after leaving storage mode.

## ADR-004: MP3 playback is required

- **Status:** Accepted
- **Date:** 2026-12-09

**Context:** The existing v1 sound library (`SD/Sounds`, 28 files, ~1.6 MB) is MP3 only: 64–320 kbps, 22.05/44.1/48 kHz, mono and stereo.

**Decision:** Firmware decodes MP3 on the ESP32-S3. WAV support is optional.

**Consequences:** An MP3 decoder library is needed. I2S output must follow each file's sample rate (or resample). The whole compressed library fits into PSRAM (8 MB) and can be cached for low-latency retrigger; decoded PCM (~33 MB) does not fit.

*Correction 2026-12-09:* the ~33 MB figure was based on wrong duration estimates. Measured total is 108 s; as 44.1 kHz mono 16-bit PCM that is ~9.6 MB — still too large for 8 MB PSRAM, conclusion unchanged.

## ADR-005: File naming and uniform sound format

- **Status:** Accepted, amended by ADR-033
- **Date:** 2026-12-09

**Context:** v1 used bare numbers (`0001.mp3`) plus a sprite sheet and an Excel mapping; assigning sound to image required the spreadsheet. v1 MP3s had mixed sample rates, bitrates and channel counts.

**Decision:** Each tile asset pair shares one base name `NNNN_name` (4-digit number + lowercase ASCII name): `NNNN_name.mp3` and `NNNN_name.png`. All sounds are re-encoded to one format: MP3 CBR 128 kbps, 44.1 kHz, mono, no ID3 tags. Images are one PNG per tile. Originals in `SD/` stay untouched; output goes to `SD_v2/`.

**Consequences:** Pairing is visible from the file name alone; firmware can auto-assign by matching base names. One I2S configuration suffices. Re-encoding 64 kbps sources to 128 kbps does not restore lost quality. Mono assumes a single speaker (per product listing, unverified).

*Path update 2026-12-09:* v1 originals moved to `referenz/SD_v1/`; v2 output now lives in `SD/` (was `SD_v2/`).

## ADR-006: 5x3 grid with pages

- **Status:** Accepted (amended by ADR-025: grid size selectable, 5x3 stays default)
- **Date:** 2026-12-09

**Context:** v1 has 28 sounds; 4x3 (ADR-002) holds only 11 per screen. Variants 4x3/5x3 with pages, 7x4 (+bar or gear tile) and 8x4 were compared in `docs/layouts.html`.

**Decision:** 5x3 grid, 14 sound tiles + gear tile bottom right per page. Tile size ~150x149 px (~20x20 mm at 5.0"). More sounds → more pages, switched by horizontal swipe. Page indicator (dots) sits inside the gear tile.

**Consequences:** 28 sounds = exactly 2 pages; the 29th sound opens page 3. Tiles are nearly square, so the square v1 images need no cropping. Images should be pre-scaled to tile size (see open questions).

## ADR-007: Sort mode in settings

- **Status:** Accepted
- **Date:** 2026-12-09

**Context:** Users want to reorder tiles on the device without editing `config.json` on the PC.

**Decision:** New settings entry "Sortierung". It shows the tile grid in a distinct edit look (like "Kacheln anpassen"); a tile is moved by press-and-drag and dropped at a new position. No sound playback in this mode.

**Consequences:** Tile order is stored in `config.json` as an ordered list, independent of the file number prefix (`NNNN_` becomes an ID, not a position). Dragging across pages needs edge-hover page flipping. Touch driver must deliver continuous move events (capacitive panel supports this). Drop behaviour (insert vs. swap) is an open question.

## ADR-008: Sort mode drops by insert-and-shift

- **Status:** Accepted
- **Date:** 2026-12-09

**Context:** ADR-007 left open whether dropping a tile inserts it or swaps it with the target.

**Decision:** Insert and shift: the dragged tile takes the target position, all tiles in between move up/down by one (like a phone home screen), also across pages.

**Consequences:** Tiles must animate to their new positions while dragging (if animations are enabled, ADR-010). Order list in `config.json` is a simple remove+insert.

## ADR-009: Images scaled on the device

- **Status:** Accepted
- **Date:** 2026-12-09

**Context:** Images are 240x240 PNG; 5x3 tiles are ~150x149 px. Options were pre-scaling on the PC or scaling at runtime.

**Decision:** Keep source images as they are on the SD card; the firmware decodes and scales them to the tile size (once, at load time) and caches the result in PSRAM.

**Consequences:** Users can drop any image size onto the card. Load time grows with image size; a sane upper limit (e.g. 480x480) should be enforced or warned about. 30 tiles x 150x149 x 2 bytes (RGB565) ≈ 1.3 MB PSRAM for the cache. "Fill" vs. "fit" (ADR-010) is applied during this scaling step.

## ADR-010: Display and sound options in settings

- **Status:** Accepted (sound section superseded by ADR-011)
- **Date:** 2026-12-09

**Context:** The layout mockup (`docs/layouts.html`) had display toggles that proved useful; playback behaviour should also be configurable.

**Decision:** Settings get two additional sections (global, stored in `config.json`):
- **Bildformat:** Größe füllen/einpassen (switch), Beschriftung (switch), Rahmen um Bilder (switch), Animationen (switch: press glow/scale, page swipe, sort shifting).
- **Sound:** Erneutes Drücken = Neustart oder zu Ende spielen (switch).

2026-12-10: Default for "Beschriftung" is off (user).

**Consequences:** Changing "Größe" requires re-scaling the image cache. Animations off reduces redraw load (relevant if the display really is SPI). Further sound options are pending (see open questions).

## ADR-011: Playback behaviour

- **Status:** Accepted
- **Date:** 2026-12-09

**Context:** ADR-010 had a single switch (restart vs. play to end). Further options were discussed: parallel playback, stop on 2nd press, per-tile modes, loop, fade-out, volume limit, stop-all gesture.

**Decision:**
- One sound at a time: pressing another tile stops the running sound and starts the new one (no mixing).
- Settings "Sound" → "Erneutes Drücken" is a 3-way choice: Neustart / Zu Ende spielen / Stopp.
- Settings "Sound" → "Ausblenden beim Stoppen" (switch): short fade-out (~100 ms) whenever a sound is cut off (stop, restart, or switch to another tile).
- Not adopted: mixing, per-tile play mode, loop, volume limit, stop-all gesture.

**Consequences:** Single decoder/stream is enough → lower CPU and RAM load. With fade-out enabled, a new sound starts ~100 ms later (or fade and start overlap briefly — to be decided in implementation).

## ADR-012: "Alle Bilder verkleinern" action

- **Status:** Accepted, amended by ADR-037
- **Date:** 2026-12-09

**Context:** ADR-009 lets users put any image size on the card; large images slow down loading.

**Decision:** Settings "Bildformat" get an action button "Alle Bilder verkleinern": every image in `/images` whose longer side exceeds 240 px is downscaled to max. 240 px, keeping the aspect ratio, and overwritten on the SD card. Smaller images are left untouched.

**Consequences:** Firmware needs an image encoder (PNG, and JPG if supported) in addition to the decoder. Overwriting is irreversible → confirmation dialog first; write to a temp file and rename to survive power loss. Progress display needed (seconds per image possible). Not available while storage mode is active.

## ADR-013: Image formats PNG and JPG

- **Status:** Accepted, amended by ADR-037
- **Date:** 2026-12-09

**Context:** ADR-009 (scaling on device) and ADR-012 (downscale action) need a defined set of image formats.

**Decision:** The firmware reads PNG and JPG (`.png`, `.jpg`, `.jpeg`, extension matched case-insensitively). "Alle Bilder verkleinern" writes the result in the same format as the source.

**Consequences:** Decoders and encoders for both formats are required. Progressive JPGs and PNGs with alpha/palette must be handled or reported as unsupported on the info page. v1 images are PNG; no conversion needed.

## ADR-014: Additional firmware features

- **Status:** Accepted, amended by ADR-026, ADR-040
- **Date:** 2026-12-10

**Context:** Feature ideas collected after the settings mockup; user selected a subset.

**Decision:** Adopted:
- **New file detection:** after storage mode (and at boot), new pairs `NNNN_name.mp3` + `NNNN_name.png|jpg` not yet in `config.json` are offered for adding ("N neue Sounds gefunden – hinzufügen?"), appended at the end of the order.
- **Screensaver:** dim/blank after a configurable idle time; the first touch only wakes the display and never triggers a sound.
- **Page names:** each page can have a title, shown on the board (e.g. next to the page dots) and in sort/edit modes.
- **WiFi web UI:** upload files, assign sound/image/label, reorder, play remotely from a phone/PC browser. Also the fallback if USB storage mode is not possible (see open questions).
- **Backup & factory reset:** save/restore `config.json` to/from a backup file on the SD card; reset settings to defaults (files on the card stay).

Not adopted: auto-trimming leading silence, firmware update from SD, long-press quick menu, most-played sorting, random tile.

**Consequences:** WiFi stack + web server + upload handling increase flash/RAM use and need a settings entry (SSID/AP mode). Web UI and device UI must not write `config.json` concurrently. Page names need a text keyboard on the device (LVGL keyboard widget).

## ADR-015: Battery power

- **Status:** Accepted
- **Date:** 2026-12-10

**Context:** The device should work without a USB cable.

**Decision:** Add a LiPo battery with charge/boost circuitry and a battery level indicator (voltage via divider on an ADC pin). Screensaver (ADR-014) doubles as power saving.

**Consequences:** Check whether the Freenove board already has a battery connector/charger; otherwise external module. Needs a free ADC-capable GPIO. Battery level shown on the board and info page. Enclosure must hold the battery.

## ADR-016: Microphone recording onto tiles

- **Status:** Accepted
- **Date:** 2026-12-10

**Context:** Recording own sounds directly on the device makes it independent of a PC.

**Decision:** Add an I2S MEMS microphone (e.g. INMP441). In the tile editor, a "Aufnehmen" function records a new sound for that tile and saves it to the SD card under the tile's base name.

**Consequences:** Needs 3 free GPIOs (I2S SCK/WS/SD) or a second I2S port. Storage format is open: WAV is simple but makes WAV playback mandatory (ADR-004 has WAV as optional); MP3 encoding on the ESP32-S3 is possible but CPU-heavy. Recording UI needs max length, level meter, and trim/retake.

## ADR-017: Battery via external power module and I2C fuel gauge

- **Status:** Proposed
- **Date:** 2026-12-10

**Context:** ADR-015 adopted battery power. The schematic shows no battery connector or charger, and there is no free ADC pin for voltage measurement.

**Decision:** Use an external LiPo charger + 5 V boost module (power-bank style) feeding the board's USB-C input. Battery level via an I2C fuel gauge (e.g. MAX17048, address 0x36) on the existing touch I2C bus (IO19/IO20, header P2/P4).

**Consequences:** No board modification needed. Charging through the module's own USB port; flashing/serial still via the board's USB-C. Fuel gauge shares the bus with GT911 (no address conflict). Amp idle current (~13 mA) and backlight dominate standby draw → screensaver should switch backlight off.

## ADR-018: Microphone on shared I2S clocks, data on IO43

- **Status:** Proposed
- **Date:** 2026-12-10

**Context:** ADR-016 adopted microphone recording. No free GPIOs exist; an I2S mic needs BCLK, WS and one data-in line.

**Decision:** Run I2S full-duplex: the INMP441 shares BCLK (IO0) and WS (IO18) with the NS4168; its data output goes to IO43 (UART0 TX, header P1). IO43 is reconfigured as I2S data-in after boot.

**Consequences:** Serial log output after boot is lost (use logging over WiFi instead). Flashing is unaffected (bootloader runs before the app reconfigures IO43, mic is unclocked then). Playback and recording share one sample rate; playback is stopped while recording anyway. Not yet verified on hardware — test with a breadboard before committing the enclosure design.

## ADR-019: WiFi hotspot upload replaces USB storage mode

- **Status:** Accepted
- **Date:** 2026-12-10

**Context:** USB mass storage is not practical on this board (no native USB, see KNOWN-ISSUES). Removing the SD card is not an option for the user. BLE (Web Bluetooth) was considered: slower (~20–100 KB/s estimated), Chrome/Edge only, no iPhone, custom protocol needed.

**Decision:** Settings entry "Storage-Modus" becomes "WLAN-Upload". Switching it on starts the device's own WiFi access point (no home network needed) and the web UI from ADR-014. The display shows SSID, password and URL, plus QR codes for joining the WiFi and opening the page. The hotspot switches off automatically after a configurable idle time.

**Consequences:** Works from any browser, including iPhone. Joining a home WiFi is not planned (can be added later via WiFiManager). Uploads write to the SD card while the firmware runs: write to temp file + rename, re-scan and reload `config.json` after an upload batch (feeds ADR-014 new-file detection). Board stays usable during upload; tiles whose files are being replaced are reloaded afterwards. WiFi radio raises power draw → relevant for battery (ADR-015).

## ADR-020: UI term "Button" instead of "Kachel"

- **Status:** Accepted
- **Date:** 2026-12-10

**Context:** The German UI used "Kachel" for the sound tiles (e.g. "Kacheln anpassen" in ADR-002/007).

**Decision:** All user-visible German text uses "Button" ("Buttons anpassen", "Button-Editor", "Button halten und ziehen"). Code and English docs keep the term "tile".

**Consequences:** Menu names quoted in earlier ADRs ("Kacheln anpassen") read as "Buttons anpassen". Mockups (`docs/mockup.html`, `docs/layouts.html`) are updated.

## ADR-021: UI language setting (German / English)

- **Status:** Accepted
- **Date:** 2026-12-10

**Context:** The user wants to switch the device UI language under Settings → Aussehen.

**Decision:** New row "Sprache / Language" in Aussehen with a segmented control "Deutsch | English"; default German; stored in `config.json`. All device UI strings live in a string table keyed by ID (no hard-coded text in UI code). Sound/button labels are not translated — they come from file names or the user's own label.

**Consequences:** Firmware needs an i18n layer from the start (cheap now, expensive to retrofit). Both languages fit the Latin-1 glyph range of one LVGL font. More languages are possible later; Latin-script ones only need strings, Cyrillic/Greek need extra glyphs (more flash), CJK/Arabic need large fonts and/or RTL support (see OPEN-QUESTIONS). The WiFi web UI should follow the same language setting.

## ADR-022: Themes, animations and extra features (software only)

- **Status:** Accepted, amended by ADR-026, ADR-035, ADR-036
- **Date:** 2026-12-10

**Context:** Brainstorm of software-only ideas (2026-12-10); everything needing extra hardware was excluded by the user.

**Decision:** Accepted:
- **Themes:** accent colour (presets + colour wheel); theme packs (e.g. construction, arcade, retro terminal, comic); colour per page; button border in the image's dominant colour (computed once when the image is loaded/cached); theme file on the SD card (JSON: colours, font, background, button shape), uploadable via WiFi; button shapes (square, rounded, round, arcade 3D).
- **Animations:** selectable press effect (glow, press-in, wobble, bounce, ripple, confetti); progress shown as a ring around the button; equalizer bars over the image while playing; idle gags (a random button wobbles now and then); animated images per button (GIF or sprite sheet).
- **Sound:** pitch/tempo per button (stored in `config.json` next to the volume offset); sound chain (one button plays several sounds in sequence — still one sound at a time, ADR-011).
- **Misc:** statistics page (press counts per sound, totals).

Rejected: background image, seasonal themes, level-driven pulsing, screen FX per button, page transition effects, start animation, hold effects (echo/reverse/stutter), favourites page, quiz, memory, reaction game, kids mode, party mode, loop station, all networking ideas (phone remote, ESP-NOW, MQTT, PC shortcuts, Discord), long-press name, slideshow screensaver, night mode, Easter egg.

**Consequences:** Theme system must be data-driven from the start (built-in packs use the same format as SD theme files). Animated images and equalizer bars cost PSRAM and CPU on the RGB panel → limit to the visible page, decode frames lazily, and allow switching them off via "Animationen" (ADR-010). Pitch/tempo needs resampling in the audio path (ESP32-audioI2S has no built-in pitch shift — to be checked). Press counts are written to SD batched (not per press) to limit card wear.

## ADR-023: Animated GIF as third image format; equalizer off by default

- **Status:** Accepted, amended by ADR-028
- **Date:** 2026-12-10

**Context:** ADR-022 accepted "animated images". The user's intent: animated GIF files are allowed next to PNG/JPG and play in the UI.

**Decision:** The firmware also reads `.gif` (case-insensitive). Animated GIFs play wherever the button image is shown (board, button editor, previews). Setting "GIF-Animationen abspielen" (Animationen section, default on; also off when the Animationen master switch is off) shows the first frame instead. Sprite sheets are not used. The equalizer bars (ADR-022) default to off.

**Consequences:** Needs a GIF decoder (LVGL 9 ships one, `LV_USE_GIF`; capacity on this board unverified). Decoded frames live in PSRAM — only GIFs on the visible page run. "Alle Bilder verkleinern" (ADR-012) must re-encode animated GIFs frame by frame or skip them and report it; to be decided at implementation. The WiFi upload accepts `.gif`.

2026-12-10 (user): "Alle Bilder verkleinern" skips animated GIFs. Setting renamed to "GIFs abspielen". When a number has both PNG/JPG and GIF, the GIF is shown while GIFs play, the static image when off (confirmed by user 2026-12-10).

## ADR-024: Remaining UI decisions before the board arrives

- **Status:** Accepted, amended by ADR-040
- **Date:** 2026-12-10

**Context:** Open questions from the idea list and earlier ADRs (ADR-014, ADR-021, ADR-005) answered by the user.

**Decision:**
- No PIN lock for the settings.
- Info page stays as in the mockup (SD usage, file counts, missing/broken files, firmware version).
- Screensaver (ADR-014): default after 10 min without touch; shows the board dimmed. First touch only wakes.
- UI languages: German and English only; no language files on the SD card.
- Sounds are loudness-normalized (EBU R128 target −16 LUFS, `normalize_mp3.ps1 -Loudnorm`); originals stay in `referenz/SD_v1/`.
- ADR-017 (battery) and ADR-018 (microphone) stay Proposed; decided later.

**Consequences:** Per-button volume offsets become a fine-tuning tool, not a necessity. Single-pass loudnorm on clips of 1–4 s is approximate: measured −14.7 to −18.5 LUFS, crickets (0011) −23 LUFS (quiet ambient sound) — adjust via per-button volume if needed. The i18n layer stays simple (two built-in string tables).

## ADR-025: Selectable grid size

- **Status:** Accepted
- **Date:** 2026-12-10

**Context:** ADR-006 fixed the board at 5x3 with pages. The user wants the grid size as a setting.

**Decision:** Setting "Raster" in Bildformat: 3×2, 4×3, 5×3 (default), 6×4. At 800×480 with 8 px gaps the buttons are about 256×228, 190×149, 150×149 and 124×110 px (5, 11, 14, 23 sounds per page). The gear always takes the bottom-right cell; button order (ADR-007) is one linear list, so changing the grid only re-splits it into pages. Edit and sort modes use the same grid.

**Consequences:** The image cache (ADR-009) is rebuilt for the new button size when the grid changes (progress indicator, like "Größe"). Labels and the gear icon scale with the grid; at 6×4 labels are hard to read. GIF cost (ADR-023) grows with button size — 3×2 is the worst case for decoding/scaling, 6×4 the cheapest.

## ADR-026: Web UI feature set

- **Status:** Accepted, amended by ADR-033
- **Date:** 2026-12-10

**Context:** ADR-014/ADR-019 define a web UI served over the device's own hotspot, without a detailed feature list. The user picked the features from a list; mockup: `docs/webui.html`.

**Decision:** Four sections, phone-first, same DE/EN language as the device (ADR-021):
- **Buttons:** grid grouped by page as on the device (phone: at most 4 columns), editable page names; tap = listen in the browser, then 📡 = play on the device, ✎ = button editor (name, sound, image, volume, pitch, tempo, chain, trim, crop); sort by drag & drop; "Neuer Button" wizard (sound → image → name, number and file names automatic, appended at the end).
- **Dateien:** multi-file upload (drag & drop, progress), file list with size and SD usage, rename (button references follow), delete with confirmation, clean-up helper (missing files, files no button uses).
- **Browser-side processing** (the phone does the work, not the ESP32): crop images to 240×240, shrink GIFs to max. 240 px keeping the animation, trim sound start/end, convert to MP3 128 kbit/s mono and normalize to −16 LUFS (ADR-024).
- **Einstellungen:** all device settings, applied immediately.
- **System:** info page, statistics, full backup as ZIP download/restore, `config.json` download/upload.

Not adopted: firmware update via browser, factory reset in the web UI, WiFi name/password change, theme editor.

Play on the device from the browser is adopted again (was "phone remote" in ADR-022's rejected list; ADR-014 already listed it) — it is a single button in the web UI, no extra networking.

**Consequences:** All web assets incl. the JS libraries for MP3 encoding and GIF resizing must be served from flash/SD (no internet in AP mode) — size and licences to check when the firmware starts. Browser processing reduces the GIF risk of ADR-023 for new uploads; the 11 existing GIFs are still unchanged. ZIP backup is built on the device while streaming (~28 MB now) — speed unverified. Rename and delete must update `config.json` atomically (KNOWN-ISSUES: SD writes while running). Firmware updates stay USB-only.

## ADR-027: Toolchain Arduino (arduino-cli, ESP32 core 3.2.0)

- **Status:** Accepted
- **Date:** 2026-12-10

**Context:** Open question since ADR-001: Arduino/PlatformIO or ESP-IDF. Vendor examples and bundled libraries (Arduino_GFX, LVGL 9, ESP32-audioI2S, TAMC_GT911) are Arduino-based; the vendor tutorial (`C_Tutorial.pdf`) specifies the esp32 Arduino core 3.2.0 and OPI PSRAM. arduino-cli 1.6.0 is already installed on this PC.

**Decision:** Arduino framework, built with `arduino-cli`, core `esp32:esp32@3.2.0` pinned (vendor-tested; newest is 4.0.0). FQBN: `esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,FlashMode=qio,PartitionScheme=app3M_fat9M_16MB`. Vendor library versions from `Libraries/` are used as-is.

**Consequences:** First display test runs without porting. Core upgrades only deliberately (check vendor libs). ESP-IDF features stay reachable through the Arduino core (it runs on top of ESP-IDF). The partition scheme (3 MB app, 9.9 MB FAT) is a starting point; the web UI assets (ADR-026) may move to the FAT partition — revisit when the firmware layout is decided.

## ADR-028: Only the playing button animates its GIF

- **Status:** Accepted, amended by ADR-029
- **Date:** 2026-12-10

**Context:** ADR-023 lets all GIFs on the visible page play. The hwtest on the board (KNOWN-ISSUES "GIF playback") measured at most 38–57 decoded GIF frames/s in total with 150×149 GIFs; the current 11 GIFs need ~164 frames/s together (10–25 fps each). Halving the frame rate or shrinking below button size was offered and declined by the user.

**Decision:** On the board, a button's GIF animates only while its sound plays. All other buttons show their static image: the PNG/JPG with the same number, else the GIF's first frame. When the sound ends (or is stopped), the button returns to the static image. "GIFs abspielen" (ADR-023) off = never animate. Button editor and previews animate only the one GIF they show.

**Consequences:** At most a few GIFs decode at once (overlapping sounds), each at full frame rate. Opening a GIF happens on press → start latency must stay low: keep files small, open asynchronously or pre-open the visible page's GIFs without playing them (to be measured). GIFs are still pre-shrunk to the button size (`tools/shrink_gif.ps1`; size depends on the grid, ADR-025) — on upload by the web UI (ADR-026). The web UI mockup and device mockup show the same behaviour (to update).

2026-12-10 (user, after hwtest E/F, KNOWN-ISSUES): the GIF is opened on press, not pre-opened (pre-open saves only 50–100 ms but costs ~5 KB internal RAM per GIF). The static image is hidden while the GIF plays (otherwise it is redrawn every frame). Both mockups updated.

## ADR-029: GIFs pre-shrunk once per grid size

- **Status:** Accepted, amended by ADR-030
- **Date:** 2026-12-10

**Context:** ADR-028 animates only the playing button. The board cannot shrink GIFs itself (too slow, frames > 480 px wide fail; KNOWN-ISSUES), and scaling a 150 px GIF at runtime costs CPU and blurs. The grid is selectable (ADR-025), so button sizes differ: 256×228, 190×149, 150×149, 124×110.

**Decision:** Every GIF exists in all four button sizes, made off the board (PC: `tools/shrink_gif.ps1`; web UI: in the browser on upload, ADR-026). Layout on the SD card: `images/NNNN_name.gif` is the largest variant (256×228, 3×2 grid; also the pairing file for ADR-005), the others go to `images/gif/<W>x<H>/NNNN_name.gif` (`190x149`, `150x149`, `124x110`). The firmware plays the variant of the current grid; if it is missing, it scales `images/NNNN_name.gif` at runtime and the web UI's file view flags the missing variant. Rename/delete in the web UI acts on all variants together.

**Consequences:** About 5× the storage of one size per GIF (SD card space is not a limit). Changing the grid needs no conversion on the device. The web UI's browser shrink (ADR-026 "max. 240 px") becomes "four exact sizes". `images/gif/` is skipped by the file list and the "Alle Bilder verkleinern" action.

## ADR-030: No GIF animation in the 3×2 grid

- **Status:** Accepted
- **Date:** 2026-12-10

**Context:** ADR-029 planned a 256×228 GIF variant for the 3×2 grid. On the board (KNOWN-ISSUES) a single 256×228 GIF reaches only ~13 of 25 fps and can starve the main loop (touch input delayed for seconds). Capping it to 10 fps or scaling up the 190×149 variant were offered; the user chose static images only.

**Decision:** In the 3×2 grid, GIFs never animate — buttons always show the PNG/JPG with the same number, else the first frame of the GIF (scaled once, like any image, ADR-009). There is no 256×228 variant. Card layout (replaces ADR-029's): `images/NNNN_name.gif` = 190×149 (4×3; largest animated variant and pairing file), `images/gif/150x149/` and `images/gif/124x110/` for 5×3 and 6×4. The "GIFs abspielen" setting shows a hint in 3×2 ("im 3×2-Raster nur Standbild").

**Consequences:** About 40 % less GIF storage. 3×2 needs no GIF decoding at all. The firmware must still keep GIF decoding from starving touch input in the other grids.

## ADR-031: Firmware structure and config.json schema v1

- **Status:** Accepted, amended by ADR-032
- **Date:** 2026-12-10

**Context:** Firmware work starts (user: milestone 1 = "Board-Kern"; ArduinoJson approved). ADR-003 (Proposed) only sketched the config file. The hwtest proved the hardware paths (display, touch polling, SD, audio task, LVGL GIF).

**Decision:**
- **Sketch:** `firmware/soundboard/` (Arduino, ADR-027), one module per concern: `hw` (display, backlight, touch, SD, LVGL glue + `S:` file system), `audio_player` (own FreeRTOS task on core 0, command queue, one sound at a time, ADR-011), `config` (load/save `/config.json`, file scan, auto-assign), `image_cache` (decode PNG/JPG once, scale to button size, bake rounded corners, RGB565 in PSRAM, ADR-009), `ui_board`, `ui_settings`, `i18n` (DE/EN string table, ADR-021). Libraries: vendor libs in `firmware/libraries/` + ArduinoJson 7.4.3 (single header).
- **config.json schema v1** (`"schema": 1`): `settings` object (volume, grid, retrigger, fade, brightness, lang, gif, anim, fit, labels, …), `buttons` array in board order — each `{ "id": "NNNN_name", "label"?, "db"? }`; files are found by base name in `/sounds` and `/images` (ADR-005). Unknown keys are kept when the firmware saves. Missing file → button shows a warning icon. Written as temp file + rename.
- **First boot / new files:** no `config.json` → created from all sound files, sorted by number. Milestone 1 appends new sound files at the end automatically (the confirmation prompt of ADR-014 follows with the settings milestone).
- **Board interaction:** sound starts on *click* (release without swipe), not on press, so a swipe never plays a sound; page change by horizontal swipe gesture, instant (no scroll animation) in milestone 1. GIF per ADR-028/029/030; static image hidden while the GIF plays.
- **Version counters:** "firmware vX.Y.Z" (`FW_VERSION`) and "config schema N" are independent.

2026-12-11: scaled button images are also cached on the card in `/cache/<W>x<H>/<id>.565` (RGB565 + header with source size/mtime); boot 7–9 s → 1.4 s. `/cache` is regenerated automatically and may be deleted any time; the web UI hides it.

**Consequences:** Tap latency includes the finger-up time (~50–150 ms) in exchange for swipe safety — revisit if it feels slow. Rounded corners cost nothing at render time but need a cache rebuild when shape or grid changes. Audio and LVGL share the SD SPI bus from two cores (worked in hwtest).

## ADR-032: Settings milestone scope and device-side simplifications

- **Status:** Accepted, amended by ADR-036, ADR-037
- **Date:** 2026-12-11

**Context:** Milestone 2 of the firmware (ADR-031). The user chose the scope: settings sidebar as in `docs/mockup.html` plus new-file prompt, screensaver, button editor, sort mode and basic theming. Several mockup details are costly on the RGB panel or need a lot of extra UI.

**Decision:**
- **Sections:** Allgemein (brightness, master volume, design dark/light, language, screensaver Aus/5/10/30 min, default 10), Sound (press again: restart/finish/stop, fade-out ~100 ms), Bildformat (grid, fill/fit, labels, frame), Theme (accent presets from the mockup, button shape square/rounded), Animationen (master switch, GIFs abspielen), Buttons anpassen ›, Sortierung ›, Info. WLAN-Upload and Statistik are shown greyed ("kommt später"); theme packs, colour wheel, page colours, image-colour border, round/arcade shapes, press effects, progress ring, equalizer, idle gags and "Alle Bilder verkleinern" follow later.
- **Applying changes:** every control acts immediately on the setting; brightness and volume take effect live. Changes that need new button images (grid, fit, frame, design, shape) rebuild the image cache when leaving the settings. `config.json` is written once when leaving the settings, the editor (Speichern) or sort mode (Fertig) — not on every slider move.
- **Image cache key:** `/cache/<W>x<H>_<params>/` per size, background, shape and fit, so switching back and forth does not re-decode.
- **Frame on (mockup default):** button = tile card with the image inset 5 px (label below the image when labels are on); a playing GIF covers the whole button.
- **Edit and sort modes:** same grid as the board; the hazard look is a yellow/black striped background visible in the gaps, and the gear cell becomes "Fertig" (sort mode: plus page arrows). No hazard bar on top (it would need a second image-cache size).
- **Button editor:** label (on-screen QWERTZ keyboard with ä ö ü ß; empty = name from the file), volume −12…+6 dB relative to master, preview. No file picker, pitch, tempo or chain on the device yet (web UI, ADR-026).
- **Sort:** hold a button (~0.4 s), drag, drop = insert and shift (ADR-008), also across pages by holding at the left/right screen edge. The page re-lays out while dragging without move animation.
- **New files (ADR-014):** at boot, sound files not in `config.json` are offered in a dialog ("N neue Sounds gefunden – hinzufügen?"); "Später" asks again next boot. The very first boot (no `config.json`) adds everything without asking.
- **Screensaver (ADR-024):** after the idle time without touch (and no sound playing) the backlight dims to 10 %; the first touch only wakes.

2026-12-11: firmware version for this milestone is v0.2.0; config keys added to schema 1 (no schema bump, old files still load): `frame`, `design`, `accent`, `screensaver`, button `label` written only when set by the user.

**Consequences:** The board UI needs a mode (play/edit/sort) and a button order that can be reordered together with the image cache. Fade-out delays a new sound by ~100 ms. More SD space for cache variants (~1.2 MB each). Strings move to one DE/EN table (X-macro) as the count grows.

## ADR-033: Web UI built without libraries; sound edits are non-destructive

- **Status:** Accepted
- **Date:** 2026-12-11

**Context:** ADR-026 planned browser-side MP3 encoding, GIF resizing and a device-built ZIP backup, using JS libraries served by the device. The user asked for the remaining work to be done autonomously overnight; downloads need the user's OK, and nothing may come from the internet in hotspot mode.

**Decision:**
- One self-written page `firmware/webui/index.html` (no framework, no third-party code), gzipped into the firmware by `tools/build_webui.py` (`webui_gz.h`, ~23 KB). Look and flow follow `docs/webui.html`.
- **Trim and loudness are not baked into the file:** trim start/end is stored per button (`"trim": [s, e]` in seconds) and loudness becomes the button's dB offset (−12…+6), measured in the browser (K-weighted, gated, 400 ms blocks, target −16 LUFS, calibrated so the bundled ffmpeg-loudnorm sounds give 0 dB). No MP3 encoder in the browser; uploads keep their format (MP3, WAV, M4A/AAC, OGG, FLAC, Opus — whatever the audio library plays).
- **GIF variants:** own GIF decoder + LZW encoder in the page; the three ADR-029 sizes are made by cover-scale + centre-crop with nearest-neighbour on palette indices (no re-quantisation, frame timing kept), plus a 240×240 PNG still from the first frame. Verified lossless round trip on the bundled GIFs.
- **Images:** crop in a canvas to 240×240 PNG.
- **Full backup = ZIP built in the browser** (stored, CRC32) from the files the device streams; restore reads stored/deflate ZIPs (`DecompressionStream`) and uploads file by file, `config.json` last.
- Local test without the device: `tools/webui_mock.py` (Python, stdlib only) mocks the API on `localhost:8765` (`.claude/launch.json` "webui-mock").

**Consequences:** Amends ADR-026 (no MP3 conversion, ZIP built by the browser) and ADR-005 (uniform MP3 format only for the bundled sounds; uploads may be other formats, the trim start of non-MP3/WAV files is not supported, see KNOWN-ISSUES). Original files are never altered, so a trim can be undone. GIF shrink quality is nearest-neighbour (no Lanczos like `tools/shrink_gif.ps1`).

## ADR-034: Web server inside the firmware

- **Status:** Accepted
- **Date:** 2026-12-11

**Context:** ADR-019/026 need an HTTP server while the board keeps playing. LVGL and `config.json` are not thread-safe.

**Decision:**
- Arduino `WebServer` on port 80 in its own task (core 0). All LVGL/config access is guarded by one recursive mutex (`web::lock()`, also held by `loop()`); the server task only changes data and sets pending flags (rebuild cache, refresh, theme, play, stop, rescan, restart) that `loop()` applies.
- JSON API under `/api/…` (state, settings, button edit/new/delete, order, pages, play/stop, upload/delete/rename, rescan, stats) and `/sd/<path>` file streaming; `/cache` is never served. Uploads go to a temp file + rename; only `/sounds`, `/images`, the two GIF size folders, `/themes`, `/config.json` (→ restart) and `/stats.json` are writable. Rename updates the buttons that point to the file.
- Hotspot "Soundboard-XXXX" (last MAC bytes), WPA2, password = word + 4 digits, stored in `config.json` (`wifipass`, never sent to the web UI), new one via "Neu" on the device. QR codes for WiFi and URL on the device.
- Auto-off after the chosen time (5/10/30 min, default 10) **without HTTP requests**; the open page sends a ping every 20 s, so the hotspot stays on while a browser is open. The screensaver does not start while a client is connected.

**Consequences:** WiFi costs ~60 KB internal RAM while on (118 → 60 KB free, measured). The device has no clock: the page sends today's date once for "statistics since". The API is open to anyone in the hotspot (password protected WiFi only).

## ADR-035: Speed, chain and trim playback

- **Status:** Accepted
- **Date:** 2026-12-11

**Context:** ADR-022 wanted pitch and tempo per button. ESP32-audioI2S has no pitch shifter or time stretch; real-time resampling on the ESP32 next to GIF decoding is too costly.

**Decision:**
- One control "Tempo / Tonhöhe" 50–200 % (`"rate"`): varispeed by changing the I2S sample clock (patch `setRateFactor()` in the vendor `Audio` library, `.claude/rules/audio-patches.md`). Pitch and tempo change together, like a record player. No separate pitch or tempo.
- Chain (`"chain"`: up to 3 other button ids) plays after the button's own sound, one sound at a time (ADR-011); edited in the web UI only (the device editor shows it).
- Trim start: byte seek from the MP3 frame header / WAV header bitrate; trim end: time-based (part length / rate).
- Equalizer bars: 5 one-pole bands computed in the library's `audio_process_i2s` hook, log-scaled, independent of the volume knob.

**Consequences:** Amends ADR-022 (pitch/tempo). Trim is exact only for CBR files; VBR may be off by a fraction of a second.

## ADR-036: Theme packs and shapes on the device

- **Status:** Accepted
- **Date:** 2026-12-11

**Context:** ADR-022 themes, ADR-032 postponed packs, page colours, image-colour border, round/arcade shapes, press effects, ring and idle gags.

**Decision:**
- **Pack format** (built-in = same JSON as `/themes/*.json` on the card): `name`, `name_en`, `bg`, `tile`, `panel`, `line`, `text`, `dim`, `accent`, `border`, `bordercolor` (colour or `"accent"`), `shadow`, `glow`, `pattern` (`stripes`/`dots`). Built-in: Standard, Baustelle, Arcade, Terminal, Comic (colours from `docs/mockup.html`). Choosing a pack sets its accent; dark/light applies to "Standard" only.
- **Colour per page:** background mixed 40 % with one of 8 hues per page. **Border from image colour:** 4 px border in the most frequent saturated colour, computed when the image cache is built.
- **Shapes:** square, rounded, round, arcade (round + ring + 3D shadow, pressed = 4 px down). Round shapes store the cached image as RGB565A8 with a circular alpha mask, so page colours and patterns show in the corners (cache +50 % RAM).
- **Press effects:** glow, press-in, bounce, wobble, ripple, confetti. **Progress:** bar or ring (circle: arc; rectangles: four edge bars filled clockwise). **Idle gags:** a random button wobbles after 15 s without touch.

**Consequences:** Amends ADR-032. Any pack/shape/page-colour change rebuilds the image cache (~9–10 s first time, ~1.4 s from SD cache afterwards).

## ADR-037: Device-side additions of milestone 3

- **Status:** Accepted
- **Date:** 2026-12-11

**Context:** Remaining device items from ADR-012/014/022/032, decided without the user (overnight run, user asked for a list of decisions afterwards).

**Decision:**
- **"Alle Bilder verkleinern"** (Bildformat): images in `/images` larger than 240 px are scaled down keeping the aspect ratio and overwritten via temp file; JPG becomes PNG with the same base name (no JPG encoder on board); GIFs are skipped.
- **Button editor on the device** gains sound and image pickers (default "(passend zum Namen)") and the speed slider; chain and trim are shown read-only.
- **Page names** are edited in the web UI only and shown in the gear cell of each page.
- **Info → System:** "Einstellungen sichern" copies `config.json` to `/backup/config.json`; "Sicherung laden" restores it and restarts; "Werkseinstellungen" resets all settings but keeps buttons, order and the WiFi password.
- **Statistics:** press counts per button in `/stats.json`, saved at most once per minute (card wear) and when leaving the settings; top 10 + total on the device and in the web UI; reset with confirmation.
- Confirmation messages are non-modal toasts; confirmation dialogs have 52 px buttons.
- Firmware version v0.3.0, config schema stays 1 (new keys only).

**Consequences:** Amends ADR-012 (JPG → PNG), ADR-013 and ADR-032 (editor scope). The ZIP backup in the web UI is the only full backup; the device backup covers `config.json` only.

## ADR-038: Screen rotation 180°

- **Status:** Accepted
- **Date:** 2026-12-13

**Context:** In the 3D-printed case (`3D/`) the board has to be mounted upside down so the SD card slot stays reachable. The user asked for a "Bildschirm drehen" option.

**Decision:** Setting "Bildschirm drehen" (Allgemein, switch; web UI 0°/180°; config key `"rotate": 0|180`). Done in the display glue, not in LVGL: the flush callback reverses each rendered block's pixel order (= 180° turn) and draws it at the mirrored position; GT911 coordinates are then used without the board's usual axis inversion. Layout, image cache and serial test coordinates stay in the logical (user-visible) orientation. "Werkseinstellungen" keeps the rotation (mounting, not a preference). Only 0° and 180° (90° would need a portrait layout).

**Consequences:** No extra RAM and negligible CPU (one reverse per 38 400-pixel strip). `shot` dumps show the logical view; `shotraw` shows the panel as mounted. Firmware v0.3.1.

## ADR-039: Public repository, GPL-3.0, libraries as patches

- **Status:** Accepted
- **Date:** 2026-12-17

**Context:** The project goes to a public GitHub repository. The vendored libraries are 230 MB (ArduinoJson copy without licence file), the SD content is third-party material, and ESP32-audioI2S is GPL-3.0.

**Decision:**
- Licence **GPL-3.0-or-later** for everything in the repo (firmware, web UI, tools, docs, 3D case). Third-party notices in `THIRD_PARTY.md`; Montserrat font licence in `LICENSES/`.
- `firmware/libraries/` is not committed. `tools/setup_libs.ps1` fetches the pinned versions from the official Arduino library index (`arduino-cli lib download`) and applies `firmware/patches/*.patch` plus `firmware/patches/lv_conf.h`.
- Not committed (`.gitignore`): `SD/` (copyrighted sounds/images), `referenz/` (vendor material), `logs/`, SketchUp `.skb`/`.tmp`.
- Everything in the repo is English (except the German UI strings and mockup texts, which are part of the bilingual UI).
- Personal or device-identifying data (MAC address, hotspot suffix, WiFi password) stays out of the repo.

2026-12-17: the Freenove copies differ from the Arduino-index releases (ESP32-audioI2S is a newer dev state "3.1.0d"; LVGL has a FatFS compile fix, no `demos/`). Those differences are part of the patches, so a fresh setup gives the tested sources (verified: `src/` identical to the old copies).

**Consequences:** A fresh clone needs one setup run (download) before building. Every local library change must be re-exported to `firmware/patches/` (see `.claude/rules/lvgl-patches.md`). The mockups show no images without a local `SD/` folder.

## ADR-040: Screensaver dims to ~1 %, sound buttons play on the waking touch

- **Status:** Accepted
- **Date:** 2026-12-18

**Context:** User feedback on the device: the screensaver (10 % backlight, ADR-024) was too bright, and the first touch only woke the screen (ADR-014), so a sound button had to be pressed twice.

**Decision:**
- Screensaver backlight: PWM 2/255 (~1 %) instead of 10 %.
- Waking touch on a sound button (board, play mode) plays the sound and wakes the screen in one go. Any other waking touch (gear, edit/sort mode, settings, dialogs) only wakes, so nothing is changed by accident.

**Consequences:** Firmware v0.3.2. Whether 1 % is still visible enough (or flickers on the SY7200 boost) is a hand check on the device.
2026-12-18: user confirmed on the device — level fits, no flicker.
