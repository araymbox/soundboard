// UI strings DE/EN (ADR-021): one table keyed by ID, both languages side by side. Button labels are never translated.
#pragma once
#include <Arduino.h>

#define I18N_STRINGS(X) \
  X(T_LOADING, "Bilder werden geladen …", "Loading images …") \
  X(T_SETTINGS, "Einstellungen", "Settings") \
  X(T_BACK, "Zurück", "Back") \
  X(T_BACK_BOARD, "Zurück zum Board", "Back to board") \
  X(T_FIRMWARE, "Firmware", "Firmware") \
  X(T_BUTTONS, "Buttons", "Buttons") \
  X(T_MISSING, "Fehlende oder defekte Dateien", "Missing or broken files") \
  X(T_GRID, "Raster", "Grid") \
  X(T_SD_CARD, "SD-Karte", "SD card") \
  X(T_NO_SD, "Keine SD-Karte gefunden – Karte einstecken und neu starten.", "No SD card found – insert a card and restart.") \
  X(T_PAGE, "Seite", "Page") \
  X(T_SOON, "kommt später", "coming later") \
  X(T_SEC_GENERAL, "Allgemein", "General") \
  X(T_SEC_SOUND, "Sound", "Sound") \
  X(T_SEC_IMAGES, "Bildformat", "Images") \
  X(T_SEC_THEME, "Theme", "Theme") \
  X(T_SEC_ANIM, "Animationen", "Animations") \
  X(T_SEC_EDIT, "Buttons anpassen", "Edit buttons") \
  X(T_SEC_SORT, "Sortierung", "Sort") \
  X(T_SEC_WIFI, "WLAN-Upload", "WiFi upload") \
  X(T_SEC_STATS, "Statistik", "Statistics") \
  X(T_SEC_INFO, "Info", "Info") \
  X(T_BRIGHTNESS, "Helligkeit", "Brightness") \
  X(T_VOLUME, "Master-Lautstärke", "Master volume") \
  X(T_DESIGN, "Design", "Design") \
  X(T_DARK, "Dunkel", "Dark") \
  X(T_LIGHT, "Hell", "Light") \
  X(T_LANGUAGE, "Sprache", "Language") \
  X(T_LANG_HINT, "Sound-Namen bleiben wie die Dateinamen", "Sound names stay as the file names") \
  X(T_SAVER, "Bildschirmschoner", "Screensaver") \
  X(T_SAVER_HINT, "dunkelt ab ohne Berührung; erste Berührung weckt nur", "dims without touch; the first touch only wakes") \
  X(T_FLIP, "Bildschirm drehen", "Rotate screen") \
  X(T_FLIP_HINT, "um 180° – für kopfüber eingebaute Geräte", "by 180° – for devices mounted upside down") \
  X(T_OFF, "Aus", "Off") \
  X(T_PRESS_AGAIN, "Erneutes Drücken", "Press again") \
  X(T_PRESS_AGAIN_HINT, "gleicher Button, während sein Sound läuft", "same button while its sound is playing") \
  X(T_RESTART, "Neustart", "Restart") \
  X(T_FINISH, "Zu Ende", "Finish") \
  X(T_STOP, "Stopp", "Stop") \
  X(T_FADE, "Ausblenden beim Stoppen", "Fade out on stop") \
  X(T_FADE_HINT, "~100 ms Fade statt hartem Abbruch", "~100 ms fade instead of a hard cut") \
  X(T_OTHER_STOPS, "Ein anderer Button stoppt immer den laufenden Sound und startet den neuen.", "Another button always stops the current sound and starts the new one.") \
  X(T_GRID_HINT, "%d Sounds pro Seite", "%d sounds per page") \
  X(T_SIZE, "Größe", "Size") \
  X(T_FILL, "Füllen", "Fill") \
  X(T_FIT, "Einpassen", "Fit") \
  X(T_LABELS, "Beschriftung", "Labels") \
  X(T_FRAME, "Rahmen um Bilder", "Frame around images") \
  X(T_SHRINK, "Alle Bilder verkleinern", "Shrink all images") \
  X(T_APPLY_HINT, "Neue Bildgröße wird beim Verlassen der Einstellungen berechnet.", "New image size is computed when leaving the settings.") \
  X(T_ACCENT, "Akzentfarbe", "Accent colour") \
  X(T_SHAPE, "Button-Form", "Button shape") \
  X(T_SQUARE, "Eckig", "Square") \
  X(T_ROUNDED, "Abgerundet", "Rounded") \
  X(T_THEME_MORE, "Theme-Pakete, Farbrad und weitere Formen kommen später.", "Theme packs, colour wheel and more shapes come later.") \
  X(T_ANIM, "Animationen", "Animations") \
  X(T_ANIM_HINT, "Hauptschalter für alle Effekte", "Master switch for all effects") \
  X(T_GIF, "GIFs abspielen", "Play GIFs") \
  X(T_GIF_HINT, "GIF läuft, solange der Sound des Buttons spielt. Im 3×2-Raster nur Standbild", "GIF plays while its button sound plays. 3×2 grid: still image only") \
  X(T_ANIM_MORE, "Drück-Effekte, Fortschrittsring, Equalizer und Leerlauf-Gags kommen später.", "Press effects, progress ring, equalizer and idle gags come later.") \
  X(T_EDIT_HINT, "Button antippen: Name und Lautstärke ändern", "Tap a button: change name and volume") \
  X(T_SORT_HINT, "Button halten und ziehen, auch über Seiten (am Rand halten)", "Hold and drag a button, also across pages (hold at the edge)") \
  X(T_OPEN, "Öffnen", "Open") \
  X(T_SOUNDS_IMAGES, "Sounds / Bilder", "Sounds / images") \
  X(T_PAGES, "Seiten", "Pages") \
  X(T_NONE, "keine", "none") \
  X(T_DONE, "Fertig", "Done") \
  X(T_EDIT_MODE, "Bearbeiten", "Edit") \
  X(T_SORT_MODE, "Sortieren", "Sort") \
  X(T_EDIT_TITLE, "Button bearbeiten", "Edit button") \
  X(T_LABEL, "Bezeichnung", "Label") \
  X(T_LABEL_HINT, "leer = Name aus der Datei", "empty = name from the file") \
  X(T_REL_VOL, "Lautstärke relativ zum Master", "Volume relative to master") \
  X(T_PREVIEW, "Probehören", "Preview") \
  X(T_CANCEL, "Abbrechen", "Cancel") \
  X(T_SAVE, "Speichern", "Save") \
  X(T_NEW_TITLE, "Neue Sounds", "New sounds") \
  X(T_NEW_TEXT, "%d neue Sounds gefunden – hinzufügen?", "%d new sounds found – add them?") \
  X(T_LATER, "Später", "Later") \
  X(T_ADD, "Hinzufügen", "Add") \
  X(T_PACK, "Theme-Paket", "Theme pack") \
  X(T_PACK_HINT, "Design hell/dunkel gilt nur bei „Standard“", "Dark/light design only applies to “Standard”") \
  X(T_PAGECOL, "Farbe pro Seite", "Colour per page") \
  X(T_PAGECOL_HINT, "Hintergrund jeder Seite leicht eingefärbt", "Each page gets a light tint") \
  X(T_IMGBORDER, "Rand aus Bildfarbe", "Border from image colour") \
  X(T_IMGBORDER_HINT, "Hauptfarbe des Bildes als Rahmen", "Dominant image colour as border") \
  X(T_CIRCLE, "Rund", "Round") \
  X(T_ARCADE, "Arcade", "Arcade") \
  X(T_PRESSFX, "Drück-Effekt", "Press effect") \
  X(T_FX_GLOW, "Leuchten", "Glow") \
  X(T_FX_PRESS, "Eindrücken", "Press in") \
  X(T_FX_BOUNCE, "Hüpfen", "Bounce") \
  X(T_FX_WOBBLE, "Wackeln", "Wobble") \
  X(T_FX_RIPPLE, "Welle", "Ripple") \
  X(T_FX_CONFETTI, "Konfetti", "Confetti") \
  X(T_PROGRESS, "Fortschritt", "Progress") \
  X(T_BAR, "Balken", "Bar") \
  X(T_RING, "Ring", "Ring") \
  X(T_EQ, "Equalizer-Balken", "Equalizer bars") \
  X(T_EQ_HINT, "über dem Bild, solange der Sound läuft", "over the image while playing") \
  X(T_IDLE, "Leerlauf-Gags", "Idle gags") \
  X(T_IDLE_HINT, "ab und zu wackelt ein Button", "now and then a button wobbles") \
  X(T_SHRINK_HINT, "auf max. 240 px, Seitenverhältnis bleibt, GIFs werden übersprungen", "to max. 240 px, keeps aspect ratio, GIFs are skipped") \
  X(T_START, "Starten", "Start") \
  X(T_SHRINK_ASK, "Bilder in /images über 240 px werden verkleinert und überschrieben (JPG wird dabei PNG). Animierte GIFs werden übersprungen.", "Images in /images above 240 px are shrunk and overwritten (JPG becomes PNG). Animated GIFs are skipped.") \
  X(T_SHRINKING, "Bilder werden verkleinert …", "Shrinking images …") \
  X(T_SHRINK_DONE, "%d Bilder verkleinert, %d GIFs übersprungen", "%d images shrunk, %d GIFs skipped") \
  X(T_TOTAL, "Drücke gesamt", "Total presses") \
  X(T_SINCE, "seit %s", "since %s") \
  X(T_STATS_HINT, "Wird gesammelt auf die SD-Karte geschrieben, nicht bei jedem Druck.", "Written to the SD card in batches, not on every press.") \
  X(T_RESET, "Zurücksetzen", "Reset") \
  X(T_RESET_STATS_ASK, "Alle Zähler auf 0 setzen?", "Set all counters to 0?") \
  X(T_NO_PRESSES, "Noch keine Drücke gezählt.", "No presses counted yet.") \
  X(T_AP, "Hotspot starten", "Start hotspot") \
  X(T_AP_HINT, "Eigenes WLAN, kein Heimnetz nötig. Upload über jeden Browser, auch iPhone.", "Own WiFi, no home network needed. Upload from any browser, iPhone too.") \
  X(T_WIFI_NAME, "WLAN-Name", "WiFi name") \
  X(T_PASSWORD, "Passwort", "Password") \
  X(T_NEW, "Neu", "New") \
  X(T_ADDRESS, "Adresse", "Address") \
  X(T_AUTO_OFF, "Automatisch aus", "Auto off") \
  X(T_AUTO_OFF_HINT, "nach Zeit ohne Aktivität", "after time without activity") \
  X(T_QR_JOIN, "1 · WLAN verbinden", "1 · Join WiFi") \
  X(T_QR_OPEN, "2 · Seite öffnen", "2 · Open page") \
  X(T_AP_WAIT, "Warte auf Verbindung …", "Waiting for a connection …") \
  X(T_AP_CLIENTS, "%d Gerät(e) verbunden", "%d device(s) connected") \
  X(T_AP_FAIL, "Hotspot konnte nicht starten", "Hotspot could not start") \
  X(T_AP_STOP, "Beenden & neu einlesen", "Stop & rescan") \
  X(T_AP_ACTIVE, "WLAN-Upload aktiv", "WiFi upload active") \
  X(T_BACKUP, "Einstellungen sichern", "Back up settings") \
  X(T_BACKUP_HINT, "config.json nach /backup auf der SD-Karte", "config.json to /backup on the SD card") \
  X(T_RESTORE, "Sicherung laden", "Restore backup") \
  X(T_RESTORE_HINT, "ersetzt Einstellungen und Buttons, danach Neustart", "replaces settings and buttons, then restarts") \
  X(T_FACTORY, "Werkseinstellungen", "Factory settings") \
  X(T_FACTORY_HINT, "Einstellungen zurücksetzen – Buttons und Dateien bleiben", "Reset settings – buttons and files stay") \
  X(T_SAVE_BTN, "Sichern", "Back up") \
  X(T_LOAD_BTN, "Laden", "Restore") \
  X(T_RESET_ASK, "Alle Einstellungen auf Standard zurücksetzen? Buttons, Reihenfolge und Dateien bleiben.", "Reset all settings to defaults? Buttons, order and files stay.") \
  X(T_RESTORE_ASK, "Sicherung laden? Einstellungen und Buttons werden ersetzt, das Gerät startet neu.", "Restore the backup? Settings and buttons are replaced, the device restarts.") \
  X(T_DONE_OK, "Erledigt", "Done") \
  X(T_NO_BACKUP, "keine Sicherung vorhanden", "no backup yet") \
  X(T_SYSTEM, "System", "System") \
  X(T_SOUND_FILE, "Sound-Datei", "Sound file") \
  X(T_IMAGE_FILE, "Bild-Datei", "Image file") \
  X(T_FROM_ID, "(passend zum Namen)", "(matching the name)") \
  X(T_SPEED, "Tempo / Tonhöhe", "Speed / pitch") \
  X(T_CHAIN, "Danach abspielen", "Play afterwards") \
  X(T_CHAIN_WEB, "Kette und Kürzen in der Weboberfläche", "Chain and trim in the web UI") \
  X(T_WEB_BUSY, "Änderung aus der Weboberfläche …", "Change from the web UI …")

#define I18N_ENUM(id, de, en) id,
enum StrId { I18N_STRINGS(I18N_ENUM) T_COUNT };
#undef I18N_ENUM

void i18nSetLang(const String &lang);  // "de" | "en"
const char *tr(StrId id);
