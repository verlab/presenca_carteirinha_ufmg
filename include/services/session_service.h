#pragma once

#include <stdbool.h>

// Opens a class's attendance session by itself when the RTC says one of its
// scheduled sessions (class.json "sessions") is in progress and it has not been
// held today. Posts APP_EVENT_SESSION_OPENED when it does. A session still open
// after its scheduled time with nobody signed in is closed, so the next class can
// open.
bool session_service_init(void);

// Runs the check, at most once every 30 s. Call from the LVGL thread's loop: it
// touches the attendance store, the roster and the SD card, all of which belong
// to that thread.
void session_service_poll(void);
