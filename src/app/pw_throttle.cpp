#include "app/pw_throttle.h"

#include <string.h>

typedef struct {
    int fails;
    bool locked;
    uint32_t locked_until;
    uint32_t last_fail;
} gate_state_t;

static gate_state_t s_gate[PW_GATE_COUNT];

static uint32_t ceiling_ms(pw_gate_t gate) {
    return gate == PW_GATE_KIOSK ? PW_THROTTLE_KIOSK_MAX_MS : PW_THROTTLE_IDLE_MAX_MS;
}

uint32_t pw_throttle_remaining_s(pw_gate_t gate, uint32_t now_ms) {
    gate_state_t* g = &s_gate[gate];
    if (!g->locked) return 0;
    // Signed difference, so the 32-bit tick wrap is handled.
    if ((int32_t)(g->locked_until - now_ms) <= 0) {
        g->locked = false;
        return 0;
    }
    return (g->locked_until - now_ms + 999) / 1000;
}

void pw_throttle_note_failure(pw_gate_t gate, uint32_t now_ms) {
    gate_state_t* g = &s_gate[gate];
    const uint32_t max = ceiling_ms(gate);
    if (g->fails > 0 && now_ms - g->last_fail >= PW_THROTTLE_FREE_TRIES * max) g->fails = 0;
    g->last_fail = now_ms;
    if (g->fails < 32) g->fails++;  // don't overflow the doubling below
    if (g->fails <= PW_THROTTLE_FREE_TRIES) return;
    const int over = g->fails - PW_THROTTLE_FREE_TRIES - 1;  // 0 on the first locked try
    uint32_t wait = PW_THROTTLE_BASE_MS;
    for (int i = 0; i < over && wait < max; i++) wait *= 2;
    if (wait > max) wait = max;
    g->locked_until = now_ms + wait;
    g->locked = true;
}

void pw_throttle_reset(void) { memset(s_gate, 0, sizeof(s_gate)); }
