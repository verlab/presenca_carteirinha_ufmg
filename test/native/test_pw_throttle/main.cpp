// pw_throttle: the cost per wrong professor password, counted apart for the idle
// gate and the kiosk's exit gate.

#include <unity.h>

#include "app/pw_throttle.h"

static constexpr uint32_t FORGET_MS = PW_THROTTLE_FREE_TRIES * PW_THROTTLE_IDLE_MAX_MS;

void setUp(void) { pw_throttle_reset(); }
void tearDown(void) {}

static void test_free_tries_cost_nothing(void) {
    for (int i = 0; i < PW_THROTTLE_FREE_TRIES; i++) {
        pw_throttle_note_failure(PW_GATE_IDLE, 1000);
        TEST_ASSERT_EQUAL_UINT32(0, pw_throttle_remaining_s(PW_GATE_IDLE, 1000));
    }
}

static void test_lockout_starts_after_the_free_tries_and_doubles(void) {
    uint32_t now = 1000;
    for (int i = 0; i < PW_THROTTLE_FREE_TRIES; i++) pw_throttle_note_failure(PW_GATE_IDLE, now);

    pw_throttle_note_failure(PW_GATE_IDLE, now);  // 4th: 5 s
    TEST_ASSERT_EQUAL_UINT32(5, pw_throttle_remaining_s(PW_GATE_IDLE, now));
    TEST_ASSERT_EQUAL_UINT32(1, pw_throttle_remaining_s(PW_GATE_IDLE, now + 4500));  // rounded up
    TEST_ASSERT_EQUAL_UINT32(0, pw_throttle_remaining_s(PW_GATE_IDLE, now + 5000));

    now += 6000;
    pw_throttle_note_failure(PW_GATE_IDLE, now);  // 5th: 10 s
    TEST_ASSERT_EQUAL_UINT32(10, pw_throttle_remaining_s(PW_GATE_IDLE, now));
    now += 11000;
    pw_throttle_note_failure(PW_GATE_IDLE, now);  // 6th: 20 s
    TEST_ASSERT_EQUAL_UINT32(20, pw_throttle_remaining_s(PW_GATE_IDLE, now));
}

static void test_lockout_is_capped(void) {
    uint32_t now = 0;
    for (int i = 0; i < 60; i++) pw_throttle_note_failure(PW_GATE_IDLE, now);
    TEST_ASSERT_EQUAL_UINT32(PW_THROTTLE_IDLE_MAX_MS / 1000, pw_throttle_remaining_s(PW_GATE_IDLE, now));
}

static void test_correct_password_clears_it(void) {
    for (int i = 0; i < 6; i++) pw_throttle_note_failure(PW_GATE_IDLE, 0);
    TEST_ASSERT_TRUE(pw_throttle_remaining_s(PW_GATE_IDLE, 0) > 0);
    pw_throttle_reset();
    TEST_ASSERT_EQUAL_UINT32(0, pw_throttle_remaining_s(PW_GATE_IDLE, 0));
    // ...and the free tries are back.
    pw_throttle_note_failure(PW_GATE_IDLE, 0);
    TEST_ASSERT_EQUAL_UINT32(0, pw_throttle_remaining_s(PW_GATE_IDLE, 0));
}

// What one class did to the keypad must not be charged to the next.
static void test_failures_are_forgotten_after_a_quiet_spell(void) {
    uint32_t now = 1000;
    for (int i = 0; i < 12; i++) pw_throttle_note_failure(PW_GATE_IDLE, now);
    TEST_ASSERT_EQUAL_UINT32(PW_THROTTLE_IDLE_MAX_MS / 1000, pw_throttle_remaining_s(PW_GATE_IDLE, now));

    // Just short of it, the next failure still costs the full ceiling...
    now += FORGET_MS - 1;
    pw_throttle_note_failure(PW_GATE_IDLE, now);
    TEST_ASSERT_EQUAL_UINT32(PW_THROTTLE_IDLE_MAX_MS / 1000, pw_throttle_remaining_s(PW_GATE_IDLE, now));
    // ...and past it the free tries are back.
    now += FORGET_MS;
    for (int i = 0; i < PW_THROTTLE_FREE_TRIES; i++) {
        pw_throttle_note_failure(PW_GATE_IDLE, now);
        TEST_ASSERT_EQUAL_UINT32(0, pw_throttle_remaining_s(PW_GATE_IDLE, now));
    }
    pw_throttle_note_failure(PW_GATE_IDLE, now);
    TEST_ASSERT_EQUAL_UINT32(5, pw_throttle_remaining_s(PW_GATE_IDLE, now));
}

// The tick is a wrapping 32-bit millisecond counter.
static void test_lockout_survives_the_tick_wrapping(void) {
    uint32_t now = 0xFFFFF000u;  // about 4 s before the wrap
    for (int i = 0; i < PW_THROTTLE_FREE_TRIES + 1; i++) pw_throttle_note_failure(PW_GATE_IDLE, now);
    TEST_ASSERT_EQUAL_UINT32(5, pw_throttle_remaining_s(PW_GATE_IDLE, now));
    TEST_ASSERT_EQUAL_UINT32(1, pw_throttle_remaining_s(PW_GATE_IDLE, now + 4096));  // past the wrap
    TEST_ASSERT_EQUAL_UINT32(0, pw_throttle_remaining_s(PW_GATE_IDLE, now + 5000));
}

// A class spends the hour guessing at the kiosk. The professor who then takes the
// device waits seconds there, and nothing at all at the idle gate.
static void test_kiosk_guesses_do_not_lock_the_professor_out(void) {
    uint32_t now = 1000;
    for (int i = 0; i < 100; i++) {
        now += pw_throttle_remaining_s(PW_GATE_KIOSK, now) * 1000;
        pw_throttle_note_failure(PW_GATE_KIOSK, now);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(30, pw_throttle_remaining_s(PW_GATE_KIOSK, now));
        TEST_ASSERT_EQUAL_UINT32(0, pw_throttle_remaining_s(PW_GATE_IDLE, now));
    }
    TEST_ASSERT_EQUAL_UINT32(30, pw_throttle_remaining_s(PW_GATE_KIOSK, now));
    // The first typo at the idle gate is still free.
    pw_throttle_note_failure(PW_GATE_IDLE, now);
    TEST_ASSERT_EQUAL_UINT32(0, pw_throttle_remaining_s(PW_GATE_IDLE, now));
}

// ...while guessing there is still slow: no more than one try per ceiling.
static void test_kiosk_guessing_stays_slow(void) {
    uint32_t now = 0;
    int tries = 0;
    while (now < 3600000) {  // an hour, never waiting longer than needed
        pw_throttle_note_failure(PW_GATE_KIOSK, now);
        tries++;
        now += pw_throttle_remaining_s(PW_GATE_KIOSK, now) * 1000;
    }
    TEST_ASSERT_LESS_OR_EQUAL_INT(3600 / 30 + 6, tries);
}

static void test_correct_password_clears_both_gates(void) {
    for (int i = 0; i < 6; i++) {
        pw_throttle_note_failure(PW_GATE_IDLE, 0);
        pw_throttle_note_failure(PW_GATE_KIOSK, 0);
    }
    pw_throttle_reset();
    TEST_ASSERT_EQUAL_UINT32(0, pw_throttle_remaining_s(PW_GATE_IDLE, 0));
    TEST_ASSERT_EQUAL_UINT32(0, pw_throttle_remaining_s(PW_GATE_KIOSK, 0));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_free_tries_cost_nothing);
    RUN_TEST(test_lockout_starts_after_the_free_tries_and_doubles);
    RUN_TEST(test_lockout_is_capped);
    RUN_TEST(test_correct_password_clears_it);
    RUN_TEST(test_failures_are_forgotten_after_a_quiet_spell);
    RUN_TEST(test_lockout_survives_the_tick_wrapping);
    RUN_TEST(test_kiosk_guesses_do_not_lock_the_professor_out);
    RUN_TEST(test_kiosk_guessing_stays_slow);
    RUN_TEST(test_correct_password_clears_both_gates);
    return UNITY_END();
}
