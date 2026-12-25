// services/class_update against the in-memory SD card: a class's missing students
// and photos are added from an update.tar, and everything the device produced or
// the professor set - cards, attendance, settings, passwords - stays as it was.

#include <stdio.h>
#include <string.h>
#include <unity.h>

#include <string>

#include "FS.h"
#include "SD_MMC.h"
#include "app/event_bus.h"
#include "mock_freertos.h"
#include "mock_sd.h"
#include "services/class_update.h"
#include "services/config_service.h"
#include "services/roster_service.h"
#include "storage/attendance_store.h"

void setUp(void) {
    app_event_t ev;
    while (event_bus_poll(&ev)) {
    }
}
void tearDown(void) {}

// --- archive builder (mirrors tools/config-builder/src/tarball.js) -----------

static std::string s_tar;

static void tar_add(const std::string& name, const std::string& data) {
    char h[512] = {};
    snprintf(h, 100, "%s", name.c_str());
    memcpy(h + 100, "0000644", 7);
    snprintf(h + 124, 12, "%011lo", (unsigned long)data.size());
    memset(h + 148, ' ', 8);
    h[156] = '0';
    memcpy(h + 257, "ustar", 5);
    unsigned sum = 0;
    for (char ch : h) sum += (unsigned char)ch;
    snprintf(h + 148, 7, "%06o", sum);
    h[155] = ' ';
    s_tar.append(h, sizeof(h));
    s_tar += data;
    s_tar.append((512 - data.size() % 512) % 512, '\0');
}

static class_update_status_t send(void) {
    s_tar.append(1024, '\0');
    TEST_ASSERT_TRUE(class_update_claim());
    File f = SD_MMC.open(class_update_path(), "w", true);
    f.write((const uint8_t*)s_tar.data(), s_tar.size());
    f.close();
    s_tar.clear();
    TEST_ASSERT_TRUE(class_update_received(nullptr));
    class_update_status_t st = class_update_run(nullptr, nullptr);
    TEST_ASSERT_FALSE(mocksd_exists("/update.tar"));  // whatever the outcome
    return st;
}

static std::string jpeg(const char* body) { return std::string("\xFF\xD8") + body; }

static std::string read(const char* path) {
    std::string s(mocksd_file_size(path), '\0');
    mocksd_read_file(path, &s[0], s.size());
    return s;
}

// --- fixture -------------------------------------------------------------------

static const char* STUDENTS = "/students/students.json";
static const char* CLASS = "/classes/2026_2-DCC219/class.json";

static void setup_live(void) {
    mocksd_reset();
    s_tar.clear();
    mocksd_add_file("/config.json",
                    "{\"teachers\":[{\"name\":\"Prof\",\"email\":\"p@x\",\"password\":\"111111\"}]}");
    mocksd_add_file(STUDENTS,
                    "{\"version\":1,\"students\":["
                    "{\"id\":\"1\",\"name\":\"Ana\",\"rfid_uid\":\"04:A3:1B:2C\",\"note\":\"kept\"},"
                    "{\"id\":\"2\",\"name\":\"Bruno\",\"rfid_uid\":null},"
                    "{\"id\":\"3\",\"name\":\"Caio\",\"rfid_uid\":null},"
                    "{\"id\":\"9\",\"name\":\"Zeca\",\"rfid_uid\":null}]}");
    mocksd_add_file(CLASS,
                    "{\"version\":1,\"code\":\"2026_2-DCC219\",\"name\":\"Robotics\","
                    "\"color\":\"C62828\",\"timed_attendance\":true,\"min_attendance_min\":30,"
                    "\"teacher_emails\":[\"p@x\"],\"roster\":[{\"id\":\"1\",\"turma\":\"TE1\"},"
                    "{\"id\":\"2\",\"turma\":\"TE1\"},{\"id\":\"3\",\"turma\":\"TN2\"}]}");
    mocksd_add_file("/classes/2026_2-DCC219/attendance/2026-09-01.jsonl",
                    "{\"id\":\"1\",\"present\":true}\n");
    config_service_start();
    roster_service_start();
    class_update_init();
    TEST_ASSERT_EQUAL(ROSTER_OK, roster_get_status());
}

static const char* UPDATE =
    "{\"version\":1,\"class\":\"2026_2-DCC219\",\"students\":["
    "{\"id\":\"1\",\"name\":\"ANA DA SILVA\",\"turma\":\"TE1\"},"
    "{\"id\":\"9\",\"name\":\"Zeca\",\"turma\":\"TE1\"},"
    "{\"id\":\"10\",\"name\":\"Nova Aluna\",\"turma\":\"TE1\"}]}";

static const student_t* student(const char* id) {
    for (int i = 0; i < roster_student_count(); i++) {
        if (strcmp(roster_student_at(i)->id, id) == 0) return roster_student_at(i);
    }
    return nullptr;
}

static const char* turma_of(const char* id) {
    const class_rec_t* c = roster_class_at(0);
    for (int j = 0; j < c->roster_count; j++) {
        if (strcmp(roster_student_at(c->roster[j])->id, id) == 0) return c->roster_turma[j];
    }
    return nullptr;
}

// --- tests ---------------------------------------------------------------------

static void check_updated(void) {
    TEST_ASSERT_EQUAL(ROSTER_OK, roster_get_status());
    TEST_ASSERT_EQUAL_INT(5, roster_student_count());
    TEST_ASSERT_EQUAL_INT(5, roster_class_at(0)->roster_count);
    TEST_ASSERT_EQUAL_STRING("TE1", turma_of("9"));
    TEST_ASSERT_EQUAL_STRING("TE1", turma_of("10"));
    TEST_ASSERT_EQUAL_STRING("Nova Aluna", student("10")->name);
    TEST_ASSERT_EQUAL_STRING("", student("10")->rfid_uid);
}

static void test_missing_students_are_added(void) {
    setup_live();
    tar_add("update.json", UPDATE);
    class_update_status_t st = send();
    TEST_ASSERT_EQUAL_MESSAGE(CLASS_UPDATE_DONE, st.state, st.message);
    TEST_ASSERT_EQUAL_INT(2, st.enrolled);  // 9 was on the device, 10 was not
    TEST_ASSERT_EQUAL_STRING("2026_2-DCC219 updated: 2 new students, 0 new photos", st.message);
    check_updated();
    roster_service_reload();  // and the card says the same
    check_updated();
}

static void test_everything_else_is_kept(void) {
    setup_live();
    const std::string config = read("/config.json");
    char card[sizeof(student_t::rfid_uid)];
    snprintf(card, sizeof(card), "%s", student("1")->rfid_uid);
    TEST_ASSERT_TRUE(card[0] != '\0');

    tar_add("update.json", UPDATE);
    TEST_ASSERT_EQUAL(CLASS_UPDATE_DONE, send().state);
    roster_service_reload();

    TEST_ASSERT_EQUAL_STRING(card, student("1")->rfid_uid);
    TEST_ASSERT_EQUAL_STRING("Ana", student("1")->name);  // the device's own spelling
    TEST_ASSERT_TRUE(read(STUDENTS).find("\"kept\"") != std::string::npos);
    TEST_ASSERT_TRUE(config == read("/config.json"));
    TEST_ASSERT_EQUAL_STRING("{\"id\":\"1\",\"present\":true}\n",
                             read("/classes/2026_2-DCC219/attendance/2026-09-01.jsonl").c_str());
    const class_rec_t* c = roster_class_at(0);
    TEST_ASSERT_EQUAL_HEX32(0xC62828, c->color);
    TEST_ASSERT_TRUE(c->timed_attendance);
    TEST_ASSERT_EQUAL_INT(30, c->min_attendance_min);
    TEST_ASSERT_EQUAL_STRING("p@x", c->teacher_emails[0]);
}

// Nobody is removed. Who is missing is reported - but not the other turmas, which
// an update of one turma says nothing about.
static void test_students_not_in_the_update_are_kept_and_named(void) {
    setup_live();
    tar_add("update.json", UPDATE);
    class_update_status_t st = send();
    TEST_ASSERT_NOT_NULL(turma_of("2"));
    TEST_ASSERT_NOT_NULL(turma_of("3"));
    TEST_ASSERT_EQUAL_INT(1, st.not_listed);
    TEST_ASSERT_EQUAL_STRING("Bruno", st.not_listed_names);

    setup_live();  // without turmas it covers the whole class
    tar_add("update.json",
            "{\"version\":1,\"class\":\"2026_2-DCC219\",\"students\":[{\"id\":\"1\",\"name\":\"A\"}]}");
    st = send();
    TEST_ASSERT_EQUAL_INT(2, st.not_listed);
    TEST_ASSERT_EQUAL_STRING("Bruno\nCaio", st.not_listed_names);
    TEST_ASSERT_EQUAL_STRING("TE1", turma_of("1"));  // no turma given: not erased
}

// The same, when there is a new student too and class.json is written: the turmas
// already on the card must come through, not just the ones in memory.
static void test_an_update_without_turmas_keeps_them_on_the_card(void) {
    setup_live();
    tar_add("update.json",
            "{\"version\":1,\"class\":\"2026_2-DCC219\",\"students\":["
            "{\"id\":\"1\",\"name\":\"Ana\"},{\"id\":\"10\",\"name\":\"Nova Aluna\"}]}");
    TEST_ASSERT_EQUAL_INT(1, send().enrolled);
    roster_service_reload();
    TEST_ASSERT_EQUAL_STRING("TE1", turma_of("1"));
    TEST_ASSERT_EQUAL_STRING("TN2", turma_of("3"));
    TEST_ASSERT_EQUAL_STRING("", turma_of("10"));
}

static void test_a_student_can_change_turma(void) {
    setup_live();
    tar_add("update.json",
            "{\"version\":1,\"class\":\"2026_2-DCC219\",\"students\":["
            "{\"id\":\"1\",\"name\":\"Ana\",\"turma\":\"TN2\"}]}");
    class_update_status_t st = send();
    TEST_ASSERT_EQUAL_INT(1, st.turma_changed);
    TEST_ASSERT_EQUAL_INT(0, st.enrolled);
    TEST_ASSERT_EQUAL_STRING("TN2", turma_of("1"));
    roster_service_reload();
    TEST_ASSERT_EQUAL_STRING("TN2", turma_of("1"));
    TEST_ASSERT_EQUAL_INT(3, roster_class_at(0)->roster_count);
}

// class.json may list a bare id instead of an object.
static void test_a_bare_roster_id_can_get_a_turma(void) {
    setup_live();
    mocksd_add_file(CLASS,
                    "{\"version\":1,\"code\":\"2026_2-DCC219\",\"name\":\"R\",\"roster\":[\"1\",\"2\"]}");
    roster_service_reload();
    tar_add("update.json", UPDATE);
    TEST_ASSERT_EQUAL(CLASS_UPDATE_DONE, send().state);
    roster_service_reload();
    TEST_ASSERT_EQUAL(ROSTER_OK, roster_get_status());
    TEST_ASSERT_EQUAL_INT(4, roster_class_at(0)->roster_count);
    TEST_ASSERT_EQUAL_STRING("TE1", turma_of("1"));
    TEST_ASSERT_EQUAL_STRING("", turma_of("2"));
}

static void test_photos_are_added_and_replaced(void) {
    setup_live();
    mocksd_add_file("/students/photos/1.jpg", jpeg("old").c_str());
    mocksd_add_file("/students/photos/2.jpg", jpeg("two").c_str());
    roster_service_reload();
    tar_add("update.json", UPDATE);
    tar_add("students/photos/1.jpg", jpeg("new"));
    tar_add("students/photos/10.jpg", jpeg("ten"));
    tar_add("students/photos/2.jpg", jpeg("other"));    // not in the update
    tar_add("students/photos/9.jpg", "GIF89a");          // not a JPEG
    class_update_status_t st = send();
    TEST_ASSERT_EQUAL_MESSAGE(CLASS_UPDATE_DONE, st.state, st.message);
    TEST_ASSERT_EQUAL_INT(2, st.photos_written);
    TEST_ASSERT_EQUAL_INT(2, st.photos_skipped);
    TEST_ASSERT_TRUE(read("/students/photos/1.jpg") == jpeg("new"));
    TEST_ASSERT_TRUE(read("/students/photos/10.jpg") == jpeg("ten"));
    TEST_ASSERT_TRUE(read("/students/photos/2.jpg") == jpeg("two"));
    TEST_ASSERT_FALSE(mocksd_exists("/students/photos/9.jpg"));
    TEST_ASSERT_EQUAL_INT(3, roster_class_photo_count(roster_class_at(0)));  // no reload needed
}

static void test_an_oversized_photo_is_skipped(void) {
    setup_live();
    tar_add("update.json", UPDATE);
    tar_add("students/photos/10.jpg", jpeg(std::string(64 * 1024, 'x').c_str()));
    class_update_status_t st = send();
    TEST_ASSERT_EQUAL(CLASS_UPDATE_DONE, st.state);
    TEST_ASSERT_EQUAL_INT(1, st.photos_skipped);
    TEST_ASSERT_FALSE(mocksd_exists("/students/photos/10.jpg"));
}

static void test_the_same_update_twice_changes_nothing(void) {
    setup_live();
    for (int i = 0; i < 2; i++) {
        tar_add("update.json", UPDATE);
        tar_add("students/photos/10.jpg", jpeg("ten"));
        class_update_status_t st = send();
        TEST_ASSERT_EQUAL(CLASS_UPDATE_DONE, st.state);
        TEST_ASSERT_EQUAL_INT(i == 0 ? 2 : 0, st.enrolled);
        TEST_ASSERT_EQUAL_INT(i == 0 ? 1 : 0, st.photos_written);
        if (i == 1) {
            TEST_ASSERT_EQUAL_STRING("2026_2-DCC219 was already up to date", st.message);
        }
    }
    check_updated();
}

// The professor may send it while the class is running: the open session and the
// screens hold indexes and a class pointer.
static void test_an_open_session_survives(void) {
    setup_live();
    const class_rec_t* c = roster_class_at(0);
    TEST_ASSERT_TRUE(attendance_open(c->dir, "2026-09-08", 0));
    TEST_ASSERT_TRUE(attendance_set("2", true));
    const int slot = c->roster[1];

    tar_add("update.json", UPDATE);
    TEST_ASSERT_EQUAL(CLASS_UPDATE_DONE, send().state);

    TEST_ASSERT_EQUAL_PTR(c, roster_class_at(0));
    TEST_ASSERT_EQUAL_INT(slot, c->roster[1]);
    TEST_ASSERT_TRUE(attendance_is_open());
    TEST_ASSERT_TRUE(attendance_is_present("2"));
    TEST_ASSERT_TRUE(attendance_set("10", true));  // a new student can check in at once
    TEST_ASSERT_TRUE(attendance_is_present("10"));
    attendance_close();
}

static void expect_refused(const char* why) {
    const std::string students = read(STUDENTS), cls = read(CLASS);
    class_update_status_t st = send();
    TEST_ASSERT_EQUAL(CLASS_UPDATE_FAILED, st.state);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(st.message, why), st.message);
    TEST_ASSERT_TRUE(students == read(STUDENTS));
    TEST_ASSERT_TRUE(cls == read(CLASS));
    TEST_ASSERT_EQUAL_INT(4, roster_student_count());
    TEST_ASSERT_EQUAL_INT(3, roster_class_at(0)->roster_count);
}

static std::string one(const char* id, const char* name, const char* turma) {
    return std::string("{\"id\":\"") + id + "\",\"name\":\"" + name + "\",\"turma\":\"" + turma + "\"}";
}
static std::string update_of(const std::string& students) {
    return "{\"version\":1,\"class\":\"2026_2-DCC219\",\"students\":[" + students + "]}";
}

static void test_a_bad_update_changes_nothing(void) {
    setup_live();
    tar_add("update.json", "{\"version\":1,\"class\":\"DCC230\",\"students\":[" + one("1", "A", "") + "]}");
    expect_refused("no class DCC230");
    TEST_ASSERT_FALSE(mocksd_exists("/backup/previous/config.json"));  // nor is the old backup lost

    tar_add("update.json", "{\"version\":2,\"class\":\"2026_2-DCC219\",\"students\":[]}");
    expect_refused("newer firmware");
    tar_add("update.json", "{\"version\":1");
    expect_refused("damaged");
    tar_add("update.json", "{\"students\":[]}");
    expect_refused("Not a class update");
    tar_add("update.json", update_of(""));
    expect_refused("no students");
    tar_add("students/photos/1.jpg", jpeg("x"));
    expect_refused("Not a class update");

    // One bad row refuses the lot, whatever comes before it.
    tar_add("update.json", update_of(one("20", "Good", "") + "," + one("2,1", "Bad", "")));
    expect_refused("Student 2 in the update: ID has a character");
    tar_add("update.json", update_of(one("20", "Good", "") + "," + one("21", "", "")));
    expect_refused("Name and ID are required");
    tar_add("update.json", update_of(one("20", "Good", "") + "," + one("20", "Again", "")));
    expect_refused("twice");
    tar_add("update.json", update_of(one("20", "Good", "a turma far too long")));
    expect_refused("Turma too long");
}

// The two kinds of archive must not be mistaken for each other.
static void test_a_config_tar_is_refused(void) {
    setup_live();
    tar_add("config.json", "{\"teachers\":[]}");
    tar_add("students/students.json", "{\"version\":1,\"students\":[]}");
    expect_refused("full config.tar");
    tar_add("update.json", UPDATE);
    tar_add("classes/2026_2-DCC219/class.json", "{}");
    expect_refused("Not a class update");
    s_tar = "not a tar";
    expect_refused("Not a class update");
}

static void test_limits_are_checked_before_writing(void) {
    setup_live();
    std::string rows;
    for (int i = 0; i < ROSTER_MAX_CLASS_STUDENTS; i++) {
        char id[8];
        snprintf(id, sizeof(id), "s%d", i);
        rows += (i ? "," : "") + one(id, "N", "");
    }
    tar_add("update.json", update_of(rows));  // 250 more in a class of 3
    expect_refused("for one class (max 250)");
    tar_add("update.json", update_of(rows + "," + one("x", "N", "")));
    expect_refused("for one class (max 250)");
}

static void test_a_full_card_is_reported_and_can_be_repeated(void) {
    setup_live();
    mocksd_set_card_full(true, "/students/students.json");
    tar_add("update.json", UPDATE);
    expect_refused("students.json");

    // Half done: the students are on the card, the class is not. The same file
    // finishes it.
    mocksd_set_card_full(true, CLASS);
    tar_add("update.json", UPDATE);
    class_update_status_t st = send();
    TEST_ASSERT_EQUAL(CLASS_UPDATE_FAILED, st.state);
    TEST_ASSERT_NOT_NULL(strstr(st.message, "class.json"));
    TEST_ASSERT_EQUAL_INT(3, roster_class_at(0)->roster_count);
    roster_service_reload();
    TEST_ASSERT_EQUAL(ROSTER_OK, roster_get_status());

    mocksd_set_card_full(false);
    tar_add("update.json", UPDATE);
    st = send();
    TEST_ASSERT_EQUAL_MESSAGE(CLASS_UPDATE_DONE, st.state, st.message);
    TEST_ASSERT_EQUAL_INT(2, st.enrolled);
    check_updated();
}

static void test_photos_that_do_not_fit_are_reported(void) {
    setup_live();
    mocksd_set_card_full(true, "/students/photos");
    tar_add("update.json", UPDATE);
    tar_add("students/photos/10.jpg", jpeg("ten"));
    class_update_status_t st = send();
    TEST_ASSERT_EQUAL(CLASS_UPDATE_FAILED, st.state);
    TEST_ASSERT_NOT_NULL(strstr(st.message, "not every photo"));
    TEST_ASSERT_EQUAL_INT(2, st.enrolled);
    check_updated();
}

static void test_without_a_backup_nothing_is_touched(void) {
    setup_live();
    mocksd_set_card_full(true, "/backup");
    tar_add("update.json", UPDATE);
    expect_refused("Backup failed");
}

// students.json edited over the web since the last load: a second entry with the
// same id would make the next load refuse the whole file.
static void test_a_student_only_the_file_knows_is_not_doubled(void) {
    setup_live();
    std::string s = read(STUDENTS);
    s.insert(s.rfind(']'), ",{\"id\":\"10\",\"name\":\"By hand\",\"rfid_uid\":null}");
    mocksd_add_file(STUDENTS, s.c_str());
    tar_add("update.json", UPDATE);
    TEST_ASSERT_EQUAL(CLASS_UPDATE_DONE, send().state);
    roster_service_reload();
    TEST_ASSERT_EQUAL(ROSTER_OK, roster_get_status());
    TEST_ASSERT_EQUAL_INT(5, roster_student_count());
}

static void test_the_hand_over_between_the_two_threads(void) {
    setup_live();
    class_update_status_t st;
    TEST_ASSERT_TRUE(class_update_claim());
    TEST_ASSERT_TRUE(class_update_claim());  // the last request died without a word
    class_update_received("The upload was interrupted");
    class_update_get_status(&st);
    TEST_ASSERT_EQUAL(CLASS_UPDATE_FAILED, st.state);
    TEST_ASSERT_EQUAL_STRING("The upload was interrupted", st.message);
    app_event_t ev;
    while (event_bus_poll(&ev)) TEST_ASSERT_NOT_EQUAL(APP_EVENT_CLASS_UPDATE, ev.type);

    TEST_ASSERT_TRUE(class_update_claim());
    TEST_ASSERT_TRUE(class_update_received(nullptr));
    TEST_ASSERT_TRUE(event_bus_poll(&ev));
    TEST_ASSERT_EQUAL(APP_EVENT_CLASS_UPDATE, ev.type);
    TEST_ASSERT_FALSE(class_update_claim());  // the file is about to be read
    st = class_update_run(nullptr, nullptr);  // and here there is none
    TEST_ASSERT_EQUAL(CLASS_UPDATE_FAILED, st.state);
    TEST_ASSERT_TRUE(class_update_claim());
}

static void test_a_full_event_queue_is_not_a_stuck_update(void) {
    setup_live();
    app_event_t ev = {};
    ev.type = APP_EVENT_POWER_STATE;
    while (event_bus_post(&ev)) {
    }
    TEST_ASSERT_TRUE(class_update_claim());
    TEST_ASSERT_FALSE(class_update_received(nullptr));
    class_update_status_t st;
    class_update_get_status(&st);
    TEST_ASSERT_EQUAL(CLASS_UPDATE_FAILED, st.state);
    TEST_ASSERT_TRUE(class_update_claim());
}

static int s_reports, s_last_done, s_last_total;
static void on_progress(const progress_t* p, void*) {
    s_reports++;
    s_last_done = p->done;
    s_last_total = p->total;
    class_update_status_t st;  // what the web page sees meanwhile
    class_update_get_status(&st);
    TEST_ASSERT_EQUAL(CLASS_UPDATE_APPLYING, st.state);
    TEST_ASSERT_EQUAL_STRING(p->stage, st.stage);
    TEST_ASSERT_EQUAL_INT(p->done, st.done);
}

static void test_progress_reaches_the_screen_and_the_page(void) {
    setup_live();
    tar_add("update.json", UPDATE);
    tar_add("students/photos/1.jpg", jpeg("a"));
    tar_add("students/photos/9.jpg", jpeg("b"));
    s_tar.append(1024, '\0');
    File f = SD_MMC.open("/update.tar", "w", true);
    f.write((const uint8_t*)s_tar.data(), s_tar.size());
    f.close();
    s_reports = 0;
    TEST_ASSERT_EQUAL(CLASS_UPDATE_DONE, class_update_run(on_progress, nullptr).state);
    TEST_ASSERT_GREATER_THAN_INT(4, s_reports);
    TEST_ASSERT_EQUAL_INT(2, s_last_done);
    TEST_ASSERT_EQUAL_INT(2, s_last_total);
}

int main(int, char**) {
    mock_freertos_set_delay_scale(1000);
    event_bus_init();
    UNITY_BEGIN();
    RUN_TEST(test_missing_students_are_added);
    RUN_TEST(test_everything_else_is_kept);
    RUN_TEST(test_students_not_in_the_update_are_kept_and_named);
    RUN_TEST(test_an_update_without_turmas_keeps_them_on_the_card);
    RUN_TEST(test_a_student_can_change_turma);
    RUN_TEST(test_a_bare_roster_id_can_get_a_turma);
    RUN_TEST(test_photos_are_added_and_replaced);
    RUN_TEST(test_an_oversized_photo_is_skipped);
    RUN_TEST(test_the_same_update_twice_changes_nothing);
    RUN_TEST(test_an_open_session_survives);
    RUN_TEST(test_a_bad_update_changes_nothing);
    RUN_TEST(test_a_config_tar_is_refused);
    RUN_TEST(test_limits_are_checked_before_writing);
    RUN_TEST(test_a_full_card_is_reported_and_can_be_repeated);
    RUN_TEST(test_photos_that_do_not_fit_are_reported);
    RUN_TEST(test_without_a_backup_nothing_is_touched);
    RUN_TEST(test_a_student_only_the_file_knows_is_not_doubled);
    RUN_TEST(test_the_hand_over_between_the_two_threads);
    RUN_TEST(test_a_full_event_queue_is_not_a_stuck_update);
    RUN_TEST(test_progress_reaches_the_screen_and_the_page);
    return UNITY_END();
}
