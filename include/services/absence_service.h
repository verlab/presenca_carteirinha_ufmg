#pragma once
#include "app/roster.h"

// Absences (FREQ) for each student, limit is set to 25% of total classes.
// Negative when the class's history could not be read: show nothing then, a
// made-up 0 would tell a student they have no absences.
int get_absence_service(const class_rec_t* class_rec, const char* student_id, int* limit);

// Drops the cached tally, so the next lookup re-reads the session files. Call
// when the class's history may have changed behind the cache (the kiosk does it
// each time it is shown).
void absence_service_invalidate(void);
