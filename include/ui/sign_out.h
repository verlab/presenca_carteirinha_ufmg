#pragma once

#include <stdbool.h>

// Ending a professor's session, however it ends: the Sign Out button, charging
// mode, or nobody touching the device for a while. LVGL thread only.

// Closes the attendance session if one is open and signs the professor out. The
// caller navigates. Returns true when an attendance session was closed.
//
// The two go together because a session left open behind the idle gate would
// keep the schedule from opening the next class. Nothing is lost: it is all on
// the card, and reopening the date resumes it - timed arrivals included, whose
// minutes so far are written before closing.
bool ui_sign_out(void);

// Starts the timer that signs out after 10 minutes without a touch or a card, so
// a device left on a staff screen does not stay an open admin panel. Call once,
// after the screens are registered.
void ui_auto_lock_init(void);
