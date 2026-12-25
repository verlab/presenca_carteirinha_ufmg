#include "services/export_service.h"

#include <FS.h>
#include <SD_MMC.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "services/roster_service.h"
#include "storage/attendance_store.h"
#include "storage/sd_write.h"

// Cap on session dates read per class (a class won't hold more than a school
// year of daily sessions). The date list is heap-allocated to keep it off the
// (shallow, LVGL-thread) stack.
static constexpr int MAX_DAYS = 366;

void export_path_for(const class_rec_t* cls, char* out, size_t cap) {
    snprintf(out, cap, EXPORT_DIR "/%s.csv", cls ? cls->code : "");
}

bool export_exists(const class_rec_t* cls) {
    if (!cls) return false;
    char path[80];
    export_path_for(cls, path, sizeof(path));
    return SD_MMC.exists(path);
}

export_metrics_t export_metrics(const class_rec_t* cls) {
    export_metrics_t m = {};
    if (!cls) return m;
    m.student_count = cls->roster_count;

    char(*dates)[12] = (char(*)[12])malloc(MAX_DAYS * 12);
    if (!dates) return m;
    int n = attendance_list_dates(cls->dir, dates, MAX_DAYS);
    m.day_count = n;
    if (n > 0) {
        // attendance_list_dates returns newest-first.
        snprintf(m.end_date, sizeof(m.end_date), "%s", dates[0]);
        snprintf(m.start_date, sizeof(m.start_date), "%s", dates[n - 1]);
    }
    free(dates);
    return m;
}

// Absences per roster slot over `days` dates, tallied read-only so an export or
// a kiosk lookup mid-class never closes, reopens or re-folds the open session
// (doing that used to rewind timed arrivals).
// `skip_date` (optional) leaves one date out. Returns false when any date could
// not be read: the numbers would then be short by whole days, silently, in a
// file whose only use is deciding who failed for absence. `failed_date`
// (optional, 12 bytes) says which one, "" when it was memory that ran out.
static bool tally_freq(const class_rec_t* cls, char (*dates)[12], int days, int* freq,
                       const char* skip_date, progress_cb_t cb, void* ctx, char* failed_date) {
    if (failed_date) failed_date[0] = '\0';
    int total = cls->roster_count;
    const char** ids = (const char**)calloc(total > 0 ? total : 1, sizeof(const char*));
    if (!ids) return false;
    for (int j = 0; j < total; j++) {
        const student_t* st = roster_student_at(cls->roster[j]);
        ids[j] = st ? st->id : nullptr;
    }
    for (int d = 0; d < days; d++) {
        if (!skip_date || strcmp(dates[d], skip_date) != 0) {
            if (!attendance_tally_absences(cls->dir, dates[d], ids, total, freq)) {
                if (failed_date) snprintf(failed_date, 12, "%s", dates[d]);
                free(ids);
                return false;
            }
        }
        // Each iteration reads a whole session file, so this is where the time
        // goes and where the UI needs to see movement.
        if (cb) {
            progress_t p = {"Reading sessions", dates[d], d + 1, days};
            cb(&p, ctx);
        }
    }
    free(ids);
    return true;
}

export_result_t export_write_csv(const class_rec_t* cls, progress_cb_t cb, void* ctx) {
    export_result_t r = {};
    if (!cls) {
        snprintf(r.message, sizeof(r.message), "No class");
        return r;
    }
    export_path_for(cls, r.path, sizeof(r.path));

    char(*dates)[12] = (char(*)[12])malloc(MAX_DAYS * 12);
    if (!dates) {
        r.path[0] = '\0';
        snprintf(r.message, sizeof(r.message), "Out of memory");
        return r;
    }
    int days = attendance_list_dates(cls->dir, dates, MAX_DAYS);

    // FREQ = absent days per student. Fold every date once (dates outer,
    // students inner), counting a student absent whenever they aren't present.
    int total = cls->roster_count;

    int* freq = (int*)calloc(total > 0 ? total : 1, sizeof(int));
    if (!freq) {
        free(dates);
        r.path[0] = '\0';
        snprintf(r.message, sizeof(r.message), "Out of memory");
        return r;
    }

    char bad[12];
    bool tallied = tally_freq(cls, dates, days, freq, nullptr, cb, ctx, bad);
    free(dates);
    if (!tallied) {
        free(freq);
        r.path[0] = '\0';
        if (bad[0]) {
            snprintf(r.message, sizeof(r.message), "Could not read the session of %s", bad);
        } else {
            snprintf(r.message, sizeof(r.message), "Out of memory");
        }
        return r;
    }

    // Build the CSV in a heap buffer (one write), then persist it.
    size_t cap = 32 + (size_t)(total + 1) * 40;
    char* buf = (char*)malloc(cap);
    if (!buf) {
        free(freq);
        r.path[0] = '\0';
        snprintf(r.message, sizeof(r.message), "Out of memory");
        return r;
    }
    size_t len = 0;
    len += snprintf(buf + len, cap - len, "MATRICULA,FREQ\n");
    for (int j = 0; j < total; j++) {
        const student_t* st = roster_student_at(cls->roster[j]);
        if (!st) continue;
        len += snprintf(buf + len, cap - len, "%s,%d\n", st->id, freq[j]);
    }
    free(freq);

    if (!SD_MMC.exists(EXPORT_DIR)) SD_MMC.mkdir(EXPORT_DIR);
    File f = SD_MMC.open(r.path, FILE_WRITE, true);
    if (!f) {
        free(buf);
        r.path[0] = '\0';
        snprintf(r.message, sizeof(r.message), "Could not write to SD card");
        return r;
    }
    const bool written = sd_write_all(f, (const uint8_t*)buf, len);
    f.close();
    free(buf);

    if (!written) {
        r.path[0] = '\0';
        snprintf(r.message, sizeof(r.message), "Write incomplete - SD card full?");
        return r;
    }
    r.ok = true;
    r.size_bytes = (uint32_t)len;
    snprintf(r.message, sizeof(r.message), "Exported");
    return r;
}

// fill the freq[] with the absences
bool export_compute_freq(const class_rec_t* cls, int* freq, const char* skip_date) {
    if (!cls || !freq) return false;
    char(*dates)[12] = (char(*)[12])malloc(MAX_DAYS * 12);
    if (!dates) return false;
    int days = attendance_list_dates(cls->dir, dates, MAX_DAYS);
    for (int j = 0; j < cls->roster_count; j++) freq[j] = 0;
    bool ok = tally_freq(cls, dates, days, freq, skip_date, nullptr, nullptr, nullptr);
    free(dates);
    return ok;
}
