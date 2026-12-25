#include "app/text.h"

#include <stdint.h>
#include <string.h>

// Bytes in the letter that starts at `s`. A byte that starts no valid letter
// counts as one on its own, so damaged text still moves forward.
static size_t letter_len(const char* s) {
    const unsigned char c = (unsigned char)s[0];
    const size_t n = c < 0xC2 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : c < 0xF5 ? 4 : 1;
    for (size_t i = 1; i < n; i++) {
        if (((unsigned char)s[i] & 0xC0) != 0x80) return 1;
    }
    return n;
}

static uint32_t decode(const char* s, size_t len) {
    const unsigned char* b = (const unsigned char*)s;
    switch (len) {
        case 2: return (uint32_t)(b[0] & 0x1F) << 6 | (b[1] & 0x3F);
        case 3: return (uint32_t)(b[0] & 0x0F) << 12 | (uint32_t)(b[1] & 0x3F) << 6 | (b[2] & 0x3F);
        case 4: return (uint32_t)(b[0] & 0x07) << 18 | (uint32_t)(b[1] & 0x3F) << 12 |
                       (uint32_t)(b[2] & 0x3F) << 6 | (b[3] & 0x3F);
        default: return b[0];
    }
}

// The next letter of *s without case or accent, moving *s past it; 0 at the end.
static uint32_t next_plain(const char** s) {
    // U+00E0..U+00FF. A '.' is not an accented letter and stays as it is.
    static const char PLAIN[] = "aaaaaaaceeeeiiii.nooooo.ouuuuy.y";
    while (**s) {
        const size_t len = letter_len(*s);
        uint32_t c = decode(*s, len);
        *s += len;
        if (len == 1) return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
        if (c >= 0x300 && c <= 0x36F) continue;  // an accent stored apart from its letter
        if (c >= 0xC0 && c <= 0xDE && c != 0xD7) c += 0x20;  // capitals; 0xD7 is the times sign
        if (c >= 0xE0 && c <= 0xFF && PLAIN[c - 0xE0] != '.') return (uint32_t)PLAIN[c - 0xE0];
        return c;
    }
    return 0;
}

void text_copy(char* dst, size_t cap, const char* src) {
    if (!dst || cap == 0) return;
    size_t n = 0;
    while (src && src[n]) {
        const size_t len = letter_len(src + n);
        if (n + len >= cap) break;
        n += len;
    }
    if (n) memmove(dst, src, n);
    dst[n] = '\0';
}

void text_first_letter(char out[TEXT_LETTER_CAP], const char* s) {
    text_copy(out, s && s[0] ? letter_len(s) + 1 : 1, s);
}

bool text_contains(const char* hay, const char* needle) {
    if (!needle || !needle[0]) return true;
    if (!hay) return false;
    while (*hay) {
        const char* h = hay;
        const char* n = needle;
        uint32_t want;
        while ((want = next_plain(&n)) != 0 && next_plain(&h) == want) {
        }
        if (want == 0) return true;
        hay += letter_len(hay);
    }
    return false;
}

int text_compare(const char* a, const char* b) {
    if (!a) a = "";
    if (!b) b = "";
    const char* pa = a;
    const char* pb = b;
    for (;;) {
        const uint32_t ca = next_plain(&pa);
        const uint32_t cb = next_plain(&pb);
        if (ca != cb) return ca < cb ? -1 : 1;
        if (ca == 0) return strcmp(a, b);
    }
}
