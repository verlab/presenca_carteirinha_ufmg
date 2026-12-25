#pragma once

#include <stddef.h>

// Names with accents. Text on the card is UTF-8, where an accented letter is two
// bytes, so anything that looks at a name byte by byte gets it wrong: it can cut a
// letter in half, sort "Álvaro" after "Zeca", or fail to find "José" from "jose" -
// and the on-screen keyboard has no accents to type. Pure logic, native-tested.

// Copies `src` into dst[cap], always terminated. If it does not fit, it is cut
// between letters, never inside one (snprintf would leave half a letter behind,
// which also makes the CSV it ends up in invalid).
void text_copy(char* dst, size_t cap, const char* src);

// The first letter of `s`, terminated ("" when s is empty).
constexpr size_t TEXT_LETTER_CAP = 5;  // the longest UTF-8 letter, and the terminator
void text_first_letter(char out[TEXT_LETTER_CAP], const char* s);

// Is `needle` inside `hay`, ignoring case and accents on both sides? An empty
// needle matches everything.
bool text_contains(const char* hay, const char* needle);

// Alphabetical order ignoring case and accents, as strcmp reports it. Zero only
// for identical strings: "Jose" and "José" keep a fixed order between them.
int text_compare(const char* a, const char* b);
