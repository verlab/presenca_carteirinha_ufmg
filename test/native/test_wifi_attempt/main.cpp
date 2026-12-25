// When an attempt at joining a WiFi network has succeeded, failed or run out.

#include <string.h>
#include <unity.h>

#include "app/wifi_attempt.h"

static wifi_attempt_t a;

void setUp(void) { wifi_attempt_clear(&a); }
void tearDown(void) {}

static bool password_kept(void) {
    for (size_t i = 0; i < sizeof(a.pass); i++) {
        if (a.pass[i]) return true;
    }
    return false;
}

static void test_connects_and_forgets_the_password(void) {
    wifi_attempt_start(&a, "eduroam", "secret", 1000);
    TEST_ASSERT_EQUAL(WIFI_TRY_RUNNING, wifi_attempt_step(&a, 1500, nullptr, 0));
    TEST_ASSERT_EQUAL(WIFI_TRY_CONNECTED, wifi_attempt_step(&a, 2000, "eduroam", 0));
    TEST_ASSERT_EQUAL_STRING("secret", a.pass);  // the caller saves it now
    wifi_attempt_done(&a);
    TEST_ASSERT_FALSE(password_kept());
    TEST_ASSERT_EQUAL(WIFI_TRY_CONNECTED, wifi_attempt_step(&a, 99000, nullptr, 201));
}

// The device was on another network when the attempt began. That link must not
// pass for the new one, or a password nobody has tried would be saved.
static void test_the_previous_link_is_not_this_one(void) {
    wifi_attempt_start(&a, "eduroam", "typo", 0);
    TEST_ASSERT_EQUAL(WIFI_TRY_RUNNING, wifi_attempt_step(&a, 100, "home", 0));
    TEST_ASSERT_EQUAL(WIFI_TRY_FAILED, wifi_attempt_step(&a, WIFI_TRY_TIMEOUT_MS, "home", 0));
}

// The radio retries by itself, so one refusal is not the end...
static void test_a_refusal_needs_a_few_seconds(void) {
    wifi_attempt_start(&a, "eduroam", "typo", 0);
    TEST_ASSERT_EQUAL(WIFI_TRY_RUNNING, wifi_attempt_step(&a, WIFI_TRY_SETTLE_MS - 1, nullptr, 15));
    TEST_ASSERT_EQUAL(WIFI_TRY_FAILED, wifi_attempt_step(&a, WIFI_TRY_SETTLE_MS, nullptr, 15));
    TEST_ASSERT_EQUAL_STRING("Wrong password or refused", wifi_attempt_why(a.reason));
}

// ...and leaving the old network is not one at all.
static void test_other_disconnects_only_time_out(void) {
    wifi_attempt_start(&a, "eduroam", "x", 0);
    TEST_ASSERT_EQUAL(WIFI_TRY_RUNNING, wifi_attempt_step(&a, WIFI_TRY_TIMEOUT_MS - 1, nullptr, 8));
    TEST_ASSERT_EQUAL(WIFI_TRY_FAILED, wifi_attempt_step(&a, WIFI_TRY_TIMEOUT_MS, nullptr, 8));
    TEST_ASSERT_EQUAL_STRING("Timed out", wifi_attempt_why(a.reason));
}

static void test_reasons_read_as_what_they_are(void) {
    TEST_ASSERT_EQUAL_STRING("Wrong password or refused", wifi_attempt_why(202));
    TEST_ASSERT_EQUAL_STRING("Wrong password or refused", wifi_attempt_why(204));
    TEST_ASSERT_EQUAL_STRING("Network not found", wifi_attempt_why(201));
    TEST_ASSERT_EQUAL_STRING("Security type not supported", wifi_attempt_why(211));
    TEST_ASSERT_EQUAL_STRING("Timed out", wifi_attempt_why(0));
}

static void test_the_clock_may_wrap(void) {
    wifi_attempt_start(&a, "eduroam", "x", 0xFFFFFF00u);
    TEST_ASSERT_EQUAL(WIFI_TRY_RUNNING, wifi_attempt_step(&a, 0x00000100u, nullptr, 201));
    TEST_ASSERT_EQUAL(WIFI_TRY_FAILED,
                      wifi_attempt_step(&a, 0xFFFFFF00u + WIFI_TRY_SETTLE_MS, nullptr, 201));
}

static void test_dropped_attempt_does_not_come_back(void) {
    wifi_attempt_start(&a, "eduroam", "secret", 0);
    wifi_attempt_clear(&a);
    TEST_ASSERT_FALSE(password_kept());
    TEST_ASSERT_EQUAL(WIFI_TRY_NONE, wifi_attempt_step(&a, 100, "eduroam", 0));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_connects_and_forgets_the_password);
    RUN_TEST(test_the_previous_link_is_not_this_one);
    RUN_TEST(test_a_refusal_needs_a_few_seconds);
    RUN_TEST(test_other_disconnects_only_time_out);
    RUN_TEST(test_reasons_read_as_what_they_are);
    RUN_TEST(test_the_clock_may_wrap);
    RUN_TEST(test_dropped_attempt_does_not_come_back);
    return UNITY_END();
}
