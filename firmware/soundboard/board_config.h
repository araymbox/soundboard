// Board constants for Freenove FNK0115Q (ESP32-S3 N16R8, 5" 800x480 RGB). Pins: CLAUDE.md / vendor schematic.
#pragma once

#define FW_VERSION "0.3.1"   // "firmware vX.Y.Z" (independent of the config schema)
#define CONFIG_SCHEMA 1      // "config schema N" in /config.json (ADR-031)

#define PIN_BL 2
#define SD_CS 10
#define SD_MOSI 11
#define SD_SCK 12
#define SD_MISO 13
#define I2S_BCLK 0
#define I2S_LRCLK 18
#define I2S_DOUT 17
#define TP_SDA 19
#define TP_SCL 20
#define TP_RST 38
#define TP_INT 18  // shared with I2S LRCLK: only driven during GT911 reset (address select), then polling

#define LCD_W 800
#define LCD_H 480
#define GRID_GAP 8
