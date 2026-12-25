#include "app/session_guard.h"

#include <stdio.h>
#include <string.h>

#include "app/roster.h"

typedef struct {
    char dir[sizeof(((class_rec_t*)0)->dir)];  // empty = free slot
    char date[12];
} held_t;

static held_t s_held[ROSTER_MAX_CLASSES];

bool session_guard_has(const char* class_dir, const char* date) {
    if (!class_dir || !class_dir[0] || !date) return false;
    for (const held_t& h : s_held) {
        if (strcmp(h.dir, class_dir) == 0 && strcmp(h.date, date) == 0) return true;
    }
    return false;
}

void session_guard_note(const char* class_dir, const char* date) {
    if (!class_dir || !class_dir[0] || !date || !date[0]) return;
    if (session_guard_has(class_dir, date)) return;

    // A free slot, else the one with the oldest date (ISO dates sort as text).
    held_t* slot = nullptr;
    for (held_t& h : s_held) {
        if (!h.dir[0]) {
            slot = &h;
            break;
        }
        if (!slot || strcmp(h.date, slot->date) < 0) slot = &h;
    }
    // Everything held is newer: an old roll call being closed must not push out
    // what the schedule is about to ask for.
    if (slot->dir[0] && strcmp(date, slot->date) < 0) return;
    snprintf(slot->dir, sizeof(slot->dir), "%s", class_dir);
    snprintf(slot->date, sizeof(slot->date), "%s", date);
}

void session_guard_reset(void) { memset(s_held, 0, sizeof(s_held)); }
