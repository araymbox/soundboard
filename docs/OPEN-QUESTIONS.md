# Open Questions

| Date | Question | Who answers |
|---|---|---|
| 2026-12-18 | Firmware v0.3.2: screensaver at ~1 % — still visible, no flicker? Too dark/bright → tell the level. | User |
| 2026-12-11 | Firmware v0.3.1 on the board (rotation is on): does touch hit the right button upside down? Then check by hand — settings, editor + keyboard, sort by finger, screensaver, theme packs/shapes/effects (do they look right?), speed slider sound. Tap latency on release OK (ADR-031)? | User |
| 2026-12-11 | First real web UI test: Einstellungen → WLAN-Upload → Hotspot an, join with the phone via QR code, then: new button wizard (MP3 + GIF), editor (trim, crop, chain), sort, files rename/delete, settings, ZIP backup. Report anything broken. | User |
| 2026-12-11 | Review the decisions made overnight without you: ADR-033 to ADR-037 (esp. one speed control instead of separate pitch/tempo; trim/loudness stored as settings instead of re-encoding). | User |
| 2026-12-10 | Accept ADR-017 (battery via external power module + I2C fuel gauge) and ADR-018 (mic data on IO43, loses serial log)? Postponed by user 2026-12-10. | User |
| 2026-12-10 | Only if ADR-018 is accepted — microphone recordings (ADR-016): save as WAV (simple, WAV playback becomes mandatory) or encode to MP3 on the device? Max recording length? | User |
| 2026-12-10 | Split `docs/DECISIONS.md` (26 ADRs) into `docs/adr/NNNN-title.md`, keep `DECISIONS.md` as index (global rule: >15 ADRs). Postponed by user. | Claude (on user go) |
