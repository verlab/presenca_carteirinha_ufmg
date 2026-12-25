// app/text: names with accents. The name search, the roll-call order, the class
// card's initial, and cutting a name that is too long.

#include <stdlib.h>
#include <string.h>
#include <unity.h>

#include "app/text.h"

void setUp(void) {}
void tearDown(void) {}

// --- searching ---------------------------------------------------------------

// The on-screen keyboard cannot type an accent, so this is the only way to find
// these students by name.
static void test_a_plain_search_finds_accented_names(void) {
    TEST_ASSERT_TRUE(text_contains("José da Silva", "jose"));
    TEST_ASSERT_TRUE(text_contains("JOÃO CONCEIÇÃO", "conceicao"));
    TEST_ASSERT_TRUE(text_contains("Ângela Müller", "ANGELA M"));
    TEST_ASSERT_TRUE(text_contains("Inês", "ines"));
}

static void test_every_portuguese_letter_matches_its_plain_one(void) {
    TEST_ASSERT_TRUE(text_contains("áàâãéêíóôõúüç", "aaaaeeiooouuc"));
    TEST_ASSERT_TRUE(text_contains("ÁÀÂÃÉÊÍÓÔÕÚÜÇ", "aaaaeeiooouuc"));
}

static void test_an_accented_search_works_too(void) {
    TEST_ASSERT_TRUE(text_contains("Jose da Silva", "JOSÉ"));
    TEST_ASSERT_TRUE(text_contains("José da Silva", "josé"));
}

// Some systems store the accent as a separate character after the letter.
static void test_accents_stored_apart_are_ignored(void) {
    TEST_ASSERT_TRUE(text_contains("Jose\xCC\x81 da Silva", "jose da"));
    TEST_ASSERT_EQUAL(0, text_compare("Ana", "Ana"));
    TEST_ASSERT_TRUE(text_compare("Jose\xCC\x81 A", "José B") < 0);
}

static void test_search_still_rejects_what_does_not_match(void) {
    TEST_ASSERT_FALSE(text_contains("José", "josa"));
    TEST_ASSERT_FALSE(text_contains("José", "jose da"));
    TEST_ASSERT_FALSE(text_contains("", "a"));
    TEST_ASSERT_FALSE(text_contains(nullptr, "a"));
}

static void test_an_empty_search_matches_everything(void) {
    TEST_ASSERT_TRUE(text_contains("José", ""));
    TEST_ASSERT_TRUE(text_contains("José", nullptr));
    TEST_ASSERT_TRUE(text_contains("", ""));
}

// A match that starts, fails, and starts again further on.
static void test_search_restarts_after_a_partial_match(void) {
    TEST_ASSERT_TRUE(text_contains("Mariã Mariana", "mariana"));
    TEST_ASSERT_TRUE(text_contains("2023-0142", "0142"));
}

// The multiplication and division signs sit among the accented letters.
static void test_signs_between_the_letters_are_left_alone(void) {
    TEST_ASSERT_FALSE(text_contains("a×b", "a÷b"));
    TEST_ASSERT_TRUE(text_contains("a×b", "A×B"));
}

// --- ordering ----------------------------------------------------------------

static int by_name(const void* a, const void* b) {
    return text_compare(*(const char* const*)a, *(const char* const*)b);
}

static void test_accented_names_sort_where_a_reader_looks(void) {
    const char* names[] = {"Zeca", "Érica", "Bruno", "álvaro", "Eduardo", "Ana", "Fábio", "Íris"};
    qsort(names, 8, sizeof(names[0]), by_name);
    const char* want[] = {"álvaro", "Ana", "Bruno", "Eduardo", "Érica", "Fábio", "Íris", "Zeca"};
    for (int i = 0; i < 8; i++) TEST_ASSERT_EQUAL_STRING(want[i], names[i]);
}

static void test_a_shorter_name_comes_first(void) {
    TEST_ASSERT_TRUE(text_compare("João", "João Pedro") < 0);
    TEST_ASSERT_TRUE(text_compare("João Pedro", "Joao") > 0);
}

// Names equal but for the accent must not swap places between two redraws.
static void test_names_differing_only_in_accent_keep_one_order(void) {
    const int d = text_compare("Jose", "José");
    TEST_ASSERT_TRUE(d != 0);
    TEST_ASSERT_TRUE((d < 0) == (text_compare("José", "Jose") > 0));
    TEST_ASSERT_EQUAL(0, text_compare("José", "José"));
    TEST_ASSERT_TRUE(text_compare(nullptr, "a") < 0);
}

// --- copying -----------------------------------------------------------------

static void test_a_name_that_fits_is_copied_whole(void) {
    char out[6];
    text_copy(out, sizeof(out), "José");  // five bytes and the terminator
    TEST_ASSERT_EQUAL_STRING("José", out);
}

static void test_a_long_name_is_cut_between_letters(void) {
    char out[5];
    text_copy(out, sizeof(out), "José");  // one byte short: "é" does not fit
    TEST_ASSERT_EQUAL_STRING("Jos", out);
    text_copy(out, sizeof(out), "abcdef");
    TEST_ASSERT_EQUAL_STRING("abcd", out);
}

static void test_copy_edge_cases(void) {
    char out[4] = "xyz";
    text_copy(out, sizeof(out), nullptr);
    TEST_ASSERT_EQUAL_STRING("", out);
    text_copy(out, 1, "abc");
    TEST_ASSERT_EQUAL_STRING("", out);
    text_copy(out, 0, "abc");  // must not write
    text_copy(nullptr, 4, "abc");
}

// Bytes that are not valid UTF-8 (a card edited in an old program) must not stop
// or overrun anything.
static void test_damaged_text_is_survived(void) {
    char out[16];
    text_copy(out, sizeof(out), "Jos\xE9 Silva");  // Latin-1
    TEST_ASSERT_EQUAL_STRING("Jos\xE9 Silva", out);
    TEST_ASSERT_TRUE(text_contains("Jos\xE9 Silva", "silva"));
    TEST_ASSERT_TRUE(text_contains("Jos\xC3", "jos"));  // cut in the middle of a letter
    TEST_ASSERT_TRUE(text_compare("Jos\xC3", "Jos") > 0);
}

static void test_first_letter(void) {
    char out[TEXT_LETTER_CAP];
    text_first_letter(out, "Álgebra");
    TEST_ASSERT_EQUAL_STRING("Á", out);
    text_first_letter(out, "Data Structures");
    TEST_ASSERT_EQUAL_STRING("D", out);
    text_first_letter(out, "");
    TEST_ASSERT_EQUAL_STRING("", out);
    text_first_letter(out, "\xF0\x9F\x98\x80 x");
    TEST_ASSERT_EQUAL_STRING("\xF0\x9F\x98\x80", out);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_plain_search_finds_accented_names);
    RUN_TEST(test_every_portuguese_letter_matches_its_plain_one);
    RUN_TEST(test_an_accented_search_works_too);
    RUN_TEST(test_accents_stored_apart_are_ignored);
    RUN_TEST(test_search_still_rejects_what_does_not_match);
    RUN_TEST(test_an_empty_search_matches_everything);
    RUN_TEST(test_search_restarts_after_a_partial_match);
    RUN_TEST(test_signs_between_the_letters_are_left_alone);
    RUN_TEST(test_accented_names_sort_where_a_reader_looks);
    RUN_TEST(test_a_shorter_name_comes_first);
    RUN_TEST(test_names_differing_only_in_accent_keep_one_order);
    RUN_TEST(test_a_name_that_fits_is_copied_whole);
    RUN_TEST(test_a_long_name_is_cut_between_letters);
    RUN_TEST(test_copy_edge_cases);
    RUN_TEST(test_damaged_text_is_survived);
    RUN_TEST(test_first_letter);
    return UNITY_END();
}
