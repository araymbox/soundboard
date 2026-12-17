---
paths:
  - "firmware/libraries/lvgl/**"
  - "firmware/patches/**"
---
# Local patches to LVGL 9.5.0 (`firmware/libraries/lvgl`)

`firmware/libraries/` is not in git; `tools/setup_libs.ps1` downloads the pinned versions and applies `firmware/patches/lvgl.patch` + copies `firmware/patches/lv_conf.h` (ADR-039). **After changing any library file, re-export the patch** (`git diff --no-index` against a pristine copy, paths `a/src/...`) and update `firmware/patches/` — otherwise a fresh clone loses the change. Current changes (diff base: `%LOCALAPPDATA%\Arduino15\staging\libraries\lvgl-9.5.0.zip`):
- `src/libs/fsdrv/lv_fs_fatfs.c`: `FF_DIR` instead of `DIR` (compile fix taken over from the Freenove copy).

- `src/widgets/gif/lv_gif.c`
  - **Turbo mode:** after the draw buffer is created, `gif->pTurboBuffer = lv_malloc(TURBO_BUFFER_SIZE + width * height + width);` and `lv_free(gifobj->gif.pTurboBuffer)` after both `GIF_close(&gifobj->gif)` calls. LVGL 9.5 never enables AnimatedGIF's Turbo mode. Marked `/* Soundboard patch */`.
  - **Instrumentation (hwtest only):** globals `lv_gif_dbg_play_us`, `lv_gif_dbg_disp_us` around `GIF_playFrame` / disposal in `gif_next_frame_task_cb`. Remove for production firmware.
- `src/libs/gif/gif.c`, end of `DecodeLZWTurbo()`: upstream only hands decoded lines to `pfnDraw` in COOKED mode with `pFrameBuffer`; LVGL uses RAW → nothing was drawn (pixel mush). Patch: `bCooked` flag, draw loop runs for COOKED+frame buffer **or** RAW, `DrawCooked()` only when `bCooked`. Marked `/* Soundboard patch */`. Without it the Turbo patch above must be removed.
- `src/stdlib/clib/lv_mem_core_clib.c`: `lv_malloc_core`/`lv_realloc_core` use `heap_caps_*_prefer(PSRAM, then internal)` under `ESP_PLATFORM` (plain `malloc` put every block < 4 KB in internal RAM; with the settings screen `fopen()` aborted creating its lock). Marked `/* Soundboard patch */`.
- `src/lv_conf.h` (full file `firmware/patches/lv_conf.h`): `LV_USE_TINY_TTF 1` (Latin-1 UI text with umlauts; font embedded by `tools/ttf_to_c.py` → `firmware/soundboard/font_ttf.c`) and `LV_USE_QRCODE 1` (WiFi QR codes, ADR-034). Otherwise unchanged from vendor. `LV_GIF_CACHE_DECODE_DATA` is dead in 9.5 (not referenced anywhere) — don't bother.
