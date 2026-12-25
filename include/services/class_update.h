#pragma once

#include <stddef.h>
#include <stdint.h>

#include "app/progress.h"

// Class update: adds a class's missing students, and their photos, from an
// update.tar made by the config-builder ("Prepare update"). Unlike a config import
// it never replaces a file wholesale, so cards, attendance, settings and passwords
// stay as they are, and nobody is removed. The format is in
// docs/software/CONFIG_IMPORT.md 8.
//
// Two threads take part. The file server's task receives the archive onto the card
// and posts APP_EVENT_CLASS_UPDATE; the LVGL thread applies it, because that is
// where SD writes belong and what owns the roster. The status is what they share:
// the web page polls it to show how it went.

typedef enum : uint8_t {
    CLASS_UPDATE_IDLE = 0,
    CLASS_UPDATE_RECEIVING,  // the archive is coming in
    CLASS_UPDATE_QUEUED,     // on the card, waiting for the LVGL thread
    CLASS_UPDATE_APPLYING,
    CLASS_UPDATE_DONE,
    CLASS_UPDATE_FAILED,
} class_update_state_t;

typedef struct {
    class_update_state_t state;
    char message[128];  // the result, for the toast and the page (ASCII)
    char stage[32];     // while applying
    int done, total;
    char class_code[24];
    int enrolled;        // students new to the class
    int turma_changed;
    int photos_written;  // new, or different from the one on the card
    int photos_skipped;  // not a usable JPEG, or of nobody in the update
    int not_listed;      // in the class but not in the update (kept)
    char not_listed_names[400];  // one per line, as many as fit
} class_update_status_t;

constexpr size_t CLASS_UPDATE_MAX_BYTES = 16 * 1024 * 1024;

// Call once before anything below, on the LVGL thread. Repeating it is harmless.
void class_update_init(void);

// Where the archive is received: "/update.tar". Deleted once applied or refused.
const char* class_update_path(void);

// File server task: starts receiving. False while an update is waiting or running.
bool class_update_claim(void);

// File server task: the archive is on the card (`error` NULL), or could not be
// received. False when the LVGL thread could not be told, and the update is off.
bool class_update_received(const char* error);

// LVGL thread, on APP_EVENT_CLASS_UPDATE: checks everything, backs up the current
// config, adds the students, then the photos. `cb` is optional. Returns the final
// status, with state DONE or FAILED.
class_update_status_t class_update_run(progress_cb_t cb, void* ctx);

// Any thread.
void class_update_get_status(class_update_status_t* out);
