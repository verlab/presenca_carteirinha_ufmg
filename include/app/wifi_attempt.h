#pragma once

#include <stdbool.h>
#include <stdint.h>

// One attempt at joining a network: when it has succeeded, when to give up, and
// what to tell the professor. Pure logic - services/wifi_extern owns the radio and
// feeds this what it sees.

typedef enum {
    WIFI_TRY_NONE = 0,
    WIFI_TRY_RUNNING,
    WIFI_TRY_CONNECTED,
    WIFI_TRY_FAILED,
} wifi_try_t;

typedef struct {
    wifi_try_t state;
    char ssid[33];
    char pass[64];  // wiped as soon as the attempt ends
    uint32_t started_ms;
    uint8_t reason;  // of a failure; see wifi_attempt_why
} wifi_attempt_t;

// How long an attempt has before a definite refusal counts (one missed scan or one
// lost handshake is not final, and the radio retries by itself), and before it is
// given up whatever the reason.
constexpr uint32_t WIFI_TRY_SETTLE_MS = 8000;
constexpr uint32_t WIFI_TRY_TIMEOUT_MS = 20000;

void wifi_attempt_start(wifi_attempt_t* a, const char* ssid, const char* pass, uint32_t now_ms);

// Drops the attempt, running or not.
void wifi_attempt_clear(wifi_attempt_t* a);

// Advances a running attempt. `linked_ssid` is the network the radio is on (NULL or
// "" while it is on none) and `reason` its last disconnect reason since the attempt
// started (0 = none). Returns the state after the step; on WIFI_TRY_CONNECTED or
// WIFI_TRY_FAILED returned for the first time the caller acts on it, and the
// password is still there: call wifi_attempt_done() afterwards.
wifi_try_t wifi_attempt_step(wifi_attempt_t* a, uint32_t now_ms, const char* linked_ssid,
                             uint8_t reason);
void wifi_attempt_done(wifi_attempt_t* a);  // wipes the password, keeps the outcome

// A disconnect reason (wifi_err_reason_t) as an on-screen, ASCII phrase.
const char* wifi_attempt_why(uint8_t reason);
