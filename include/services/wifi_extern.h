#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "app/wifi_attempt.h"

// Station mode: joins an external WiFi network. The link state is posted as
// APP_EVENT_NET_STATE whenever it changes. LVGL thread only.

// Drives a running attempt and reports link changes. Call from loop(): an attempt
// belongs to this service, not to the screen that started it, so it is finished -
// saved, or given up - whether or not anyone is still looking.
void wifi_extern_poll(void);

// Starts connecting. The credentials are saved (for wifi_restore_saved at the
// next boot) only once the connection succeeds. An attempt that fails goes back to
// the saved network.
void wifi_connect(const char* name, const char* password);
// Where the last attempt stands. The outcome stays until the next attempt or
// wifi_try_clear().
wifi_try_t wifi_try_state(void);
void wifi_try_clear(void);
// Reconnects to the saved network, if any. Call once at boot.
void wifi_restore_saved(void);
void wifi_disconnect(void);
// Abandons an attempt that has not connected and stops the radio retrying it.
// Whatever was saved before stays saved.
void wifi_cancel(void);
// Disconnects and erases the saved network, so it is not joined at boot.
void wifi_forget(void);
// The saved network's name into `out`; false (and "") when none is saved.
bool wifi_saved_ssid(char* out, size_t cap);
// The network the radio is on right now; false (and "") when it is on none.
bool wifi_current_ssid(char* out, size_t cap);
// Why the last attempt failed, as an on-screen (ASCII) phrase.
const char* wifi_fail_reason(void);
bool wifi_is_connected(void);
void wifi_ip(char* out,  size_t cap);
