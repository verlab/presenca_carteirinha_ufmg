// session_guard: which sessions the RTC schedule must not open again.

#include <stdio.h>
#include <unity.h>

#include "app/roster.h"
#include "app/session_guard.h"

void setUp(void) { session_guard_reset(); }
void tearDown(void) {}

static void test_a_closed_session_is_remembered(void) {
    TEST_ASSERT_FALSE(session_guard_has("CS101-M1", "2026-09-01"));
    session_guard_note("CS101-M1", "2026-09-01");
    TEST_ASSERT_TRUE(session_guard_has("CS101-M1", "2026-09-01"));
    TEST_ASSERT_FALSE(session_guard_has("CS101-M1", "2026-09-02"));  // next day: due again
    TEST_ASSERT_FALSE(session_guard_has("MA110-F1", "2026-09-01"));
}

// Two classes in the same window. With room for only the last one, closing the
// second made the first due again, and the two took turns for the whole window.
static void test_overlapping_classes_are_both_remembered(void) {
    session_guard_note("CS101-M1", "2026-09-01");
    session_guard_note("MA110-F1", "2026-09-01");
    TEST_ASSERT_TRUE(session_guard_has("CS101-M1", "2026-09-01"));
    TEST_ASSERT_TRUE(session_guard_has("MA110-F1", "2026-09-01"));
}

static void test_every_class_of_the_day_fits(void) {
    char dir[24];
    // Leftovers of earlier days fill it first...
    for (int i = 0; i < ROSTER_MAX_CLASSES; i++) {
        snprintf(dir, sizeof(dir), "C%d", i);
        session_guard_note(dir, "2026-08-31");
    }
    // ...and give way to today's.
    for (int i = 0; i < ROSTER_MAX_CLASSES; i++) {
        snprintf(dir, sizeof(dir), "C%d", i);
        session_guard_note(dir, "2026-09-01");
    }
    for (int i = 0; i < ROSTER_MAX_CLASSES; i++) {
        snprintf(dir, sizeof(dir), "C%d", i);
        TEST_ASSERT_TRUE(session_guard_has(dir, "2026-09-01"));
    }
    // Closing a roll call from last month does not push any of them out.
    session_guard_note("C0", "2026-08-01");
    TEST_ASSERT_TRUE(session_guard_has("C0", "2026-09-01"));
    TEST_ASSERT_FALSE(session_guard_has("C0", "2026-08-01"));
}

static void test_noting_twice_takes_one_slot(void) {
    for (int i = 0; i < ROSTER_MAX_CLASSES * 2; i++) session_guard_note("C0", "2026-09-01");
    session_guard_note("C1", "2026-09-01");
    TEST_ASSERT_TRUE(session_guard_has("C0", "2026-09-01"));
    TEST_ASSERT_TRUE(session_guard_has("C1", "2026-09-01"));
}

static void test_empty_input_is_ignored(void) {
    session_guard_note("", "2026-09-01");
    session_guard_note(nullptr, "2026-09-01");
    session_guard_note("C0", "");
    TEST_ASSERT_FALSE(session_guard_has("", "2026-09-01"));
    TEST_ASSERT_FALSE(session_guard_has("C0", ""));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_a_closed_session_is_remembered);
    RUN_TEST(test_overlapping_classes_are_both_remembered);
    RUN_TEST(test_every_class_of_the_day_fits);
    RUN_TEST(test_noting_twice_takes_one_slot);
    RUN_TEST(test_empty_input_is_ignored);
    return UNITY_END();
}
