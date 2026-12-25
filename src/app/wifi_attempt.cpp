#include "app/wifi_attempt.h"

#include <stdio.h>
#include <string.h>

// From esp_wifi_types_generic.h, which the host build does not have.
static constexpr uint8_t R_4WAY_TIMEOUT = 15;
static constexpr uint8_t R_NO_AP_FOUND = 201;
static constexpr uint8_t R_AUTH_FAIL = 202;
static constexpr uint8_t R_HANDSHAKE_TIMEOUT = 204;
static constexpr uint8_t R_NO_AP_SECURITY = 210;
static constexpr uint8_t R_NO_AP_AUTHMODE = 211;
static constexpr uint8_t R_NO_AP_RSSI = 212;

typedef enum { WHY_UNKNOWN, WHY_PASSWORD, WHY_ABSENT, WHY_SECURITY } why_t;

static why_t classify(uint8_t reason) {
    switch (reason) {
        // An access point does not say "wrong password": it lets the handshake die.
        case R_4WAY_TIMEOUT:
        case R_AUTH_FAIL:
        case R_HANDSHAKE_TIMEOUT:
            return WHY_PASSWORD;
        case R_NO_AP_FOUND:
        case R_NO_AP_RSSI:
            return WHY_ABSENT;
        case R_NO_AP_SECURITY:
        case R_NO_AP_AUTHMODE:
            return WHY_SECURITY;
        default:
            return WHY_UNKNOWN;
    }
}

void wifi_attempt_start(wifi_attempt_t* a, const char* ssid, const char* pass, uint32_t now_ms) {
    wifi_attempt_clear(a);
    snprintf(a->ssid, sizeof(a->ssid), "%s", ssid ? ssid : "");
    snprintf(a->pass, sizeof(a->pass), "%s", pass ? pass : "");
    a->started_ms = now_ms;
    a->state = WIFI_TRY_RUNNING;
}

void wifi_attempt_clear(wifi_attempt_t* a) { memset(a, 0, sizeof(*a)); }

wifi_try_t wifi_attempt_step(wifi_attempt_t* a, uint32_t now_ms, const char* linked_ssid,
                             uint8_t reason) {
    if (a->state != WIFI_TRY_RUNNING) return a->state;
    if (linked_ssid && linked_ssid[0]) {
        // Only this network counts: the link seen may still be the previous one.
        if (strcmp(linked_ssid, a->ssid) == 0) return a->state = WIFI_TRY_CONNECTED;
    }
    const uint32_t elapsed = now_ms - a->started_ms;  // wraps correctly
    if (elapsed >= WIFI_TRY_TIMEOUT_MS ||
        (elapsed >= WIFI_TRY_SETTLE_MS && classify(reason) != WHY_UNKNOWN)) {
        a->reason = reason;
        a->state = WIFI_TRY_FAILED;
    }
    return a->state;
}

void wifi_attempt_done(wifi_attempt_t* a) { memset(a->pass, 0, sizeof(a->pass)); }

const char* wifi_attempt_why(uint8_t reason) {
    switch (classify(reason)) {
        case WHY_PASSWORD: return "Wrong password or refused";
        case WHY_ABSENT: return "Network not found";
        case WHY_SECURITY: return "Security type not supported";
        default: return "Timed out";
    }
}
