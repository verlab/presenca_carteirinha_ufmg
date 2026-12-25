#pragma once

#include <stdint.h>

// Cost per wrong professor password.
//
// Passwords are digits-only and typed on a keypad that is always available, so
// without a cost per guess the whole space is walkable by hand. After
// PW_THROTTLE_FREE_TRIES consecutive wrong ones a prompt refuses for a doubling
// interval, up to a ceiling.
//
// Each prompt has its own budget and its own ceiling, because the cost lands on
// whoever comes next. At the idle gate that is mostly the guesser. At the kiosk's
// exit gate it is the professor: students are alone with that keypad for a whole
// class, and with one shared budget a few wrong guesses there refused the
// professor's password for minutes, at the kiosk and at the idle gate. So the
// kiosk's wait stays short enough to stand through, and never leaves the kiosk. It
// gives a guesser no fresh allowance worth having: getting from one prompt to the
// other takes the password.
//
// What the short ceiling costs: at most 120 guesses an hour, typed by hand in front
// of the class. That is nothing against the 6 digits the device itself requires
// (CONFIG_MIN_PASSWORD_DIGITS), but a 4-digit password authored in config.json has
// about a 1% chance of falling per hour of it.
//
// Failures are forgotten after a quiet spell of PW_THROTTLE_FREE_TRIES ceilings.
// Otherwise the guesses of one class would still be charged to the professor's
// first typo hours later. It gives a guesser nothing: that many free tries per
// spell is the rate the ceiling already allows.
//
// Only WRONG PASSWORDS count. An empty submission is not a guess, and the
// prompts must not report one: a student leaning on OK would lock the professor
// out without typing a digit. A wrong *card* deliberately does not: students tap
// their cards all the time, and letting that lock the keypad would hand any
// passer-by a denial of service against the professor.
//
// `now_ms` is a wrapping millisecond tick (lv_tick_get() on the device).

typedef enum {
    PW_GATE_IDLE = 0,  // unlocking the device
    PW_GATE_KIOSK,     // leaving kiosk mode
    PW_GATE_COUNT,
} pw_gate_t;

constexpr int PW_THROTTLE_FREE_TRIES = 3;
constexpr uint32_t PW_THROTTLE_BASE_MS = 5000;         // after the 4th failure
constexpr uint32_t PW_THROTTLE_IDLE_MAX_MS = 300000;   // 5 min ceiling
constexpr uint32_t PW_THROTTLE_KIOSK_MAX_MS = 30000;   // 30 s ceiling

void pw_throttle_note_failure(pw_gate_t gate, uint32_t now_ms);
// A correct password, at either prompt: a professor is here, so both start over.
void pw_throttle_reset(void);
// Whole seconds still to wait at this prompt, 0 when a password may be tried.
uint32_t pw_throttle_remaining_s(pw_gate_t gate, uint32_t now_ms);
