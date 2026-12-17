// Button editor (ADR-032/033): label via on-screen keyboard, volume offset, speed, sound/image file, preview.
#pragma once

namespace editor {
void open(int buttonIdx);  // full-screen dialog on the top layer
bool isOpen();
void cancel();             // close without saving (web UI changed the buttons)
}
