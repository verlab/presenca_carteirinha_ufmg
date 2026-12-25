#pragma once

#include <stdbool.h>

// The class sessions that were already held and closed, so the RTC schedule does
// not open them again (services/session_service).
//
// The card cannot answer this: a session closed before anybody tapped has no
// file. And it has to hold more than one entry - two classes whose scheduled
// windows overlap would otherwise take turns reopening each other.
//
// RAM only, so a reboot forgets it. Sized for one entry per class per day; when
// it is full the oldest date makes room, never the current day's.

// Remembers that the session of `class_dir` on `date` (YYYY-MM-DD) was closed.
void session_guard_note(const char* class_dir, const char* date);
bool session_guard_has(const char* class_dir, const char* date);
void session_guard_reset(void);
