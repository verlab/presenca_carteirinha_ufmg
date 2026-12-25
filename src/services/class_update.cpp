#include "services/class_update.h"

#include <ArduinoJson.h>
#include <FS.h>
#include <SD_MMC.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/event_bus.h"
#include "app/photo_fit.h"
#include "app/roster.h"
#include "app/ustar.h"
#include "esp32-hal-log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "services/roster_service.h"
#include "storage/atomic_file.h"
#include "storage/backup_store.h"
#include "storage/sd_card.h"

static const char* TAG = "classupdate";

static constexpr const char* UPDATE_TAR = "/update.tar";
static constexpr const char* PHOTO_PREFIX = "students/photos/";
static constexpr int FORMAT_VERSION = 1;

static SemaphoreHandle_t s_lock = nullptr;  // guards s_status
static class_update_status_t s_status = {};

void class_update_init(void) {
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
}

const char* class_update_path(void) { return UPDATE_TAR; }

void class_update_get_status(class_update_status_t* out) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_status;
    xSemaphoreGive(s_lock);
}

static void set_status(const class_update_status_t* st) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_status = *st;
    xSemaphoreGive(s_lock);
}

bool class_update_claim(void) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool busy =
        s_status.state == CLASS_UPDATE_QUEUED || s_status.state == CLASS_UPDATE_APPLYING;
    // RECEIVING is not busy: one task receives, so a new request means the last one
    // ended without saying so.
    if (!busy) {
        memset(&s_status, 0, sizeof(s_status));
        s_status.state = CLASS_UPDATE_RECEIVING;
    }
    xSemaphoreGive(s_lock);
    return !busy;
}

bool class_update_received(const char* error) {
    class_update_status_t st = {};
    if (!error) {
        // Before the event: the LVGL thread may be done before the post returns.
        st.state = CLASS_UPDATE_QUEUED;
        set_status(&st);
        app_event_t ev = {};
        ev.type = APP_EVENT_CLASS_UPDATE;
        if (event_bus_post(&ev)) return true;
        error = "The device is busy - try again";
    }
    SD_MMC.remove(UPDATE_TAR);
    st.state = CLASS_UPDATE_FAILED;
    snprintf(st.message, sizeof(st.message), "%s", error);
    set_status(&st);
    return false;
}

// --- applying ----------------------------------------------------------------

typedef struct {
    class_update_status_t st;
    progress_cb_t cb;
    void* cb_ctx;
} run_t;

static void report(run_t* run, const char* stage, const char* detail, int done, int total) {
    snprintf(run->st.stage, sizeof(run->st.stage), "%s", stage);
    run->st.done = done;
    run->st.total = total;
    set_status(&run->st);
    if (!run->cb) return;
    progress_t p = {stage, detail, done, total};
    run->cb(&p, run->cb_ctx);
}

// Sets the outcome message. Returns false, so a refusal is one line.
static bool say(run_t* run, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(run->st.message, sizeof(run->st.message), fmt, ap);
    va_end(ap);
    return false;
}

typedef struct {
    const uint8_t* json;
    size_t json_len;
    int photos;
} contents_t;

static bool contents_visitor(const ustar_entry_t* e, void* ctx) {
    contents_t* c = (contents_t*)ctx;
    if (strcmp(e->name, "update.json") == 0) {
        c->json = e->data;
        c->json_len = e->size;
    } else {
        c->photos++;
    }
    return true;
}

static bool same_as_card(const char* path, const uint8_t* data, size_t size) {
    File f = SD_MMC.open(path, FILE_READ);
    if (!f) return false;
    bool same = f.size() == size;
    uint8_t chunk[512];
    for (size_t at = 0; same && at < size;) {
        const size_t want = size - at < sizeof(chunk) ? size - at : sizeof(chunk);
        same = f.readBytes((char*)chunk, want) == want && memcmp(chunk, data + at, want) == 0;
        at += want;
    }
    f.close();
    return same;
}

typedef struct {
    run_t* run;
    const roster_row_t* rows;
    int count;
    int done, total;
} photo_ctx_t;

static bool photo_visitor(const ustar_entry_t* e, void* ctx) {
    photo_ctx_t* p = (photo_ctx_t*)ctx;
    if (strncmp(e->name, PHOTO_PREFIX, strlen(PHOTO_PREFIX)) != 0) return true;  // update.json

    // The archive walk only let "<prefix><id>.jpg" through.
    char id[sizeof(student_t::id)] = "";
    const char* stem = e->name + strlen(PHOTO_PREFIX);
    const size_t len = strlen(stem) - strlen(".jpg");
    bool usable = len < sizeof(id);
    if (usable) {
        memcpy(id, stem, len);
        id[len] = '\0';
        bool listed = false;
        for (int i = 0; i < p->count && !listed; i++) listed = strcmp(p->rows[i].id, id) == 0;
        usable = listed && e->size >= 2 && e->size <= AVATAR_MAX_BYTES && e->data[0] == 0xFF &&
                 e->data[1] == 0xD8;  // the JPEG signature
    }

    report(p->run, "Adding photos", id, ++p->done, p->total);
    if (!usable) {
        ESP_LOGW(TAG, "skipped %s (%u bytes)", e->name, (unsigned)e->size);
        p->run->st.photos_skipped++;
        return true;
    }
    char path[80];
    snprintf(path, sizeof(path), "/students/photos/%s.jpg", id);
    // Most photos of a second update are the ones of the first, and reading one is
    // much cheaper than replacing it.
    if (!same_as_card(path, e->data, e->size)) {
        if (!atomic_file_write(path, e->data, e->size, e->name)) return false;
        p->run->st.photos_written++;
    }
    roster_note_photo(id);
    return true;
}

// The rows point into `doc`, which must outlive them.
static bool read_rows(run_t* run, JsonDocument& doc, const contents_t* c, roster_row_t* rows,
                      int* count) {
    DeserializationError err = deserializeJson(doc, (const char*)c->json, c->json_len);
    if (err) return say(run, "The update is damaged (%s)", err.c_str());
    const int version = doc["version"] | 0;
    if (version > FORMAT_VERSION) {
        return say(run, "This update needs a newer firmware on the device");
    }
    const char* code = doc["class"] | "";
    JsonArray students = doc["students"].as<JsonArray>();
    if (version < 1 || !code[0] || students.isNull()) return say(run, "Not a class update file");
    if (strlen(code) >= sizeof(run->st.class_code)) {
        return say(run, "This device has no class %.40s", code);
    }
    snprintf(run->st.class_code, sizeof(run->st.class_code), "%s", code);
    if (students.size() == 0) return say(run, "The update has no students");
    if (students.size() > (size_t)ROSTER_MAX_CLASS_STUDENTS) {
        return say(run, "Too many students for one class (max %d)", ROSTER_MAX_CLASS_STUDENTS);
    }
    for (JsonVariant v : students) {
        rows[(*count)++] = {v["id"] | "", v["name"] | "", v["turma"] | ""};
    }
    return true;
}

static bool apply(run_t* run, const uint8_t* buf, size_t len, roster_row_t* rows) {
    report(run, "Checking the update", nullptr, 0, 0);
    contents_t c = {};
    ustar_status_t us = ustar_iterate_update(buf, len, CLASS_UPDATE_MAX_BYTES, contents_visitor, &c);
    if (us == USTAR_ERR_NAME &&
        ustar_iterate(buf, len, CLASS_UPDATE_MAX_BYTES, nullptr, nullptr) == USTAR_OK) {
        return say(run, "That is a full config.tar, not a class update");
    }
    if (us != USTAR_OK || !c.json) return say(run, "Not a class update file");

    JsonDocument doc;
    int count = 0;
    if (!read_rows(run, doc, &c, rows, &count)) return false;
    if (roster_get_status() == ROSTER_OK && roster_class_index(run->st.class_code) < 0) {
        return say(run, "This device has no class %s", run->st.class_code);
    }

    // As before a config import: "Restore previous configuration" undoes this too.
    report(run, "Backing up the current config", nullptr, 0, 0);
    backup_result_t bk = backup_store_create();
    if (!bk.ok) return say(run, "Backup failed: %s", bk.message);

    report(run, "Adding students", nullptr, 0, 0);
    roster_merge_t m;
    roster_result_t r = roster_class_merge(run->st.class_code, rows, count, &m);
    run->st.enrolled = m.enrolled;
    run->st.turma_changed = m.turma_changed;
    run->st.not_listed = m.not_listed;
    memcpy(run->st.not_listed_names, m.not_listed_names, sizeof(run->st.not_listed_names));
    if (!r.ok) return say(run, "%s", r.message);

    if (c.photos) {
        SD_MMC.mkdir("/students/photos");
        photo_ctx_t p = {run, rows, count, 0, c.photos};
        if (ustar_iterate_update(buf, len, CLASS_UPDATE_MAX_BYTES, photo_visitor, &p) != USTAR_OK) {
            return say(run, "Students added, but not every photo was saved - is the card full?");
        }
    }

    const class_update_status_t* st = &run->st;
    if (!st->enrolled && !st->turma_changed && !st->photos_written) {
        say(run, "%s was already up to date", st->class_code);
    } else {
        say(run, "%s updated: %d new student%s, %d new photo%s", st->class_code, st->enrolled,
               st->enrolled == 1 ? "" : "s", st->photos_written, st->photos_written == 1 ? "" : "s");
    }
    return true;
}

static bool read_and_apply(run_t* run) {
    report(run, "Reading the update", nullptr, 0, 0);
    if (!sd_card_mount()) return say(run, "No SD card");
    File f = SD_MMC.open(UPDATE_TAR, FILE_READ);
    if (!f) return say(run, "No update file found");
    const size_t size = f.size();
    if (size == 0 || size > CLASS_UPDATE_MAX_BYTES) {
        f.close();
        return say(run, size ? "The update file is too large" : "The update file is empty");
    }
    uint8_t* buf = (uint8_t*)malloc(size);
    roster_row_t* rows = (roster_row_t*)malloc(sizeof(roster_row_t) * ROSTER_MAX_CLASS_STUDENTS);
    bool ok = false;
    if (!buf || !rows) {
        say(run, "Out of memory");
    } else if (f.readBytes((char*)buf, size) != size) {
        say(run, "Could not read the update file");
    } else {
        ok = apply(run, buf, size, rows);
    }
    f.close();
    free(rows);
    free(buf);
    return ok;
}

class_update_status_t class_update_run(progress_cb_t cb, void* ctx) {
    run_t run = {};
    run.cb = cb;
    run.cb_ctx = ctx;
    run.st.state = CLASS_UPDATE_APPLYING;
    const bool ok = read_and_apply(&run);
    // Applied or refused, it has no further use, and it is a list of names and faces.
    if (SD_MMC.exists(UPDATE_TAR) && !SD_MMC.remove(UPDATE_TAR)) {
        ESP_LOGW(TAG, "could not delete %s", UPDATE_TAR);
    }
    run.st.state = ok ? CLASS_UPDATE_DONE : CLASS_UPDATE_FAILED;
    set_status(&run.st);
    ESP_LOGI(TAG, "%s", run.st.message);
    return run.st;
}
