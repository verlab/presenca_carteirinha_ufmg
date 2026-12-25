#include "services/absence_service.h"
#include <string.h>
#include "app/roster.h"
#include "services/export_service.h"
#include "services/roster_service.h"
#include "storage/attendance_store.h"
#include <stdio.h>

static int s_freq[ROSTER_MAX_CLASS_STUDENTS];
static char s_dir[sizeof(((class_rec_t*)0)->dir)] = "";
static char s_date[12] = "";
static int s_roster_count = 0;
static bool s_valid = false;

int get_absence_service(const class_rec_t* cls, const char* student_id, int* limit) {
   if (limit) {
    if (cls && cls->total_classes > 0) {
        *limit = (cls->total_classes * 25) / 100;
    } else {
        *limit = 0;
    }
   }

    if (!cls || !student_id) return 0;

    // Tallying reads every past session file of the class, so do it once per
    // (class, open session) and answer each check-in from the cache. The open
    // session's own date is left out, so today's taps never change the numbers.
    const char* today = attendance_date();
    if (!s_valid || s_roster_count != cls->roster_count || strcmp(s_dir, cls->dir) != 0 ||
        strcmp(s_date, today) != 0) {
        s_valid = false;
        if (!export_compute_freq(cls, s_freq, today[0] ? today : nullptr)) return -1;
        snprintf(s_dir, sizeof(s_dir), "%s", cls->dir);
        snprintf(s_date, sizeof(s_date), "%s", today);
        s_roster_count = cls->roster_count;
        s_valid = true;
    }

    for (int j = 0; j < cls->roster_count; j++) {
        const student_t* st = roster_student_at(cls->roster[j]);
        if (st && strcmp(st->id, student_id) == 0) return s_freq[j];
    }
    return 0;
}

void absence_service_invalidate(void) { s_valid = false; }
