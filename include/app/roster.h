#pragma once

#include <stdint.h>
#include <string.h>

// Domain types for the SD-card student/class data (see roster_service.h for
// the on-card layout). Students live in one global registry keyed by
// university ID; classes reference them by registry index, so a student
// enrolled in several classes has exactly one record — and one RFID binding.

constexpr int ROSTER_MAX_STUDENTS = 600;   // global registry cap (see the RAM note below)
constexpr int ROSTER_MAX_CLASSES = 12;
// Per-class roster cap. Raising it widens class_rec_t and attendance_store's
// present/tap-in sets. See the RAM note below.
constexpr int ROSTER_MAX_CLASS_STUDENTS = 250;
// A class can be co-taught. Mirrors CONFIG_MAX_TEACHERS (config_service.h) —
// a class can't reference more professors than the device can hold. The
// config-builder's schema-sync test asserts the two stay equal.
constexpr int ROSTER_MAX_CLASS_TEACHERS = 8;

// A class can have many sessions per week. 
constexpr int ROSTER_MAX_SESSIONS = 4;
constexpr size_t ROSTER_CLASS_DIR_CAP = 24;  // class folder name, terminator included


// Face-verify countdown bounds (seconds) for a class's photo check-in.
constexpr int FACE_VERIFY_SECONDS_MIN = 3;
constexpr int FACE_VERIFY_SECONDS_MAX = 60;
constexpr int FACE_VERIFY_SECONDS_DEFAULT = 15;
// Timed attendance: minutes a student must wait before the confirming tap
// counts. class.json's optional "min_attendance_min".
constexpr int MIN_ATTENDANCE_MIN_DEFAULT = 45;
// What the caps cost. The two lists sized by them live in PSRAM, which is plentiful:
//
//   s_students[600]  55,200 B   600 * sizeof(student_t) (92 B)
//   s_classes[12]    62,400 B   12 * sizeof(class_rec_t) (5,200 B)
//
// Only attendance_store's present and tap-in sets are in INTERNAL RAM, the scarce
// pool (docs/software/ARCHITECTURE.md §Memory budget): 14,000 B, or 56 B for each
// +1 on ROSTER_MAX_CLASS_STUDENTS.

typedef struct {
    char id[20];        // university ID, the stable key
    char name[48];
    char rfid_uid[24];  // empty = card not matched yet (bound on first tap)
} student_t;

// A student id ends up inside a JSONL record (attendance_store) and in a folder
// name (checkin_store: /students/checkins/<id>/), neither of which escapes it. So an id may not contain anything that would break a JSON
// string or a FAT path component: control characters, '"', '\\', '/', the other
// FAT-reserved characters, or be "." / "..". Nor anything outside ASCII, or ',',
// which would split its row in the CSV export. Dashes, dots and spaces are fine.
static inline bool roster_student_id_ok(const char* id) {
    if (!id || !id[0]) return false;
    if (id[0] == '.' && (id[1] == '\0' || (id[1] == '.' && id[2] == '\0'))) return false;
    for (const char* p = id; *p; p++) {
        unsigned char ch = (unsigned char)*p;
        if (ch < 0x20 || ch >= 0x7F) return false;
        switch (ch) {
            case '"': case '\\': case '/': case ':': case '*': case '?': case '<': case '>':
            case '|': case ',':
                return false;
            default:
                break;
        }
    }
    return true;
}

// The same goes for a class folder's name, and it must fit class_rec_t::dir whole,
// or it would name another folder.
static inline bool roster_class_dir_ok(const char* dir) {
    return roster_student_id_ok(dir) && strlen(dir) < ROSTER_CLASS_DIR_CAP;
}

typedef struct {
    int8_t weekday; // 0 = sunday, 1 = monday, ..., 6 = saturday
    int16_t start_min; 
    int16_t end_min;
} session_t;

typedef struct {
    char code[24];           // e.g. "CS101-M1"
    char dir[ROSTER_CLASS_DIR_CAP];  // /classes/<dir>/ folder name (usually == code)
    char name[48];
    char schedule[40];
    // Professors who teach this class — links to config.json's teachers. A class
    // may be co-taught, so it shows for ANY of these (roster_class_matches_teacher).
    // From class.json's "teacher_emails" array; a legacy scalar "teacher_email"
    // is still accepted and lands here as a single entry.
    char teacher_emails[ROSTER_MAX_CLASS_TEACHERS][64];
    int8_t teacher_count;
    uint32_t color;
    // Photo check-in for this class (a per-class option; there is no device-wide
    // flag). When on, kiosk check-ins face-verify within face_verify_seconds and
    // save a photo. From class.json's optional "capture_photos" bool (default
    // false) + "face_verify_seconds" int (default 15, clamped).
    bool capture_photos;
    int16_t face_verify_seconds;
    // Timed (double-tap) attendance: students tap on arrival, then tap again to
    // register once >= min_attendance_min have passed (an earlier tap is
    // rejected, not recorded). From class.json's optional "timed_attendance"
    // bool + "min_attendance_min" int (default 45).
    bool timed_attendance;
    int16_t min_attendance_min;
    // Per-student class group ("turma") lives on each class.json roster entry
    // ({"id","turma"}). Parallel to roster[]: roster_turma[i] is the group of the
    // student at roster[i] IN THIS CLASS (empty when untagged). Attendance is
    // still by student index; turma is display/statistics only.
    
    session_t sessions[ROSTER_MAX_SESSIONS];
    int8_t session_count;

    int total_classes;
    
    int16_t roster[ROSTER_MAX_CLASS_STUDENTS];   // indexes into the registry
    char roster_turma[ROSTER_MAX_CLASS_STUDENTS][16];
    int roster_count;
} class_rec_t;
