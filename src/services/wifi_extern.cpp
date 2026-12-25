#include "services/wifi_extern.h"
#include <WiFi.h>
#include <Preferences.h>
#include <esp32-hal-log.h>
#include "services/wifi_ap.h"
#include "app/event_bus.h"
#include <stdio.h>
#include <string.h>

static const char* TAG = "wifi_extern";
static constexpr const char* WIFI_NAMESPACE = "wifi";
static constexpr const char* WIFI_SSID = "ssid";
static constexpr const char* WIFI_PASS= "pass";

static void save_credentials(const char* name, const char* password);

// The network being tried. It is written to NVS only once it has actually
// connected: saving up front meant a mistyped password was kept and retried by the
// radio on every boot.
static wifi_attempt_t s_try;
static bool s_events = false;

// What the WiFi event task has seen. It only sets these two; everything that
// follows from them happens in wifi_extern_poll(), on the LVGL thread, where the
// attempt lives.
static volatile bool s_link = false;
static volatile uint8_t s_reason = 0;

static bool s_link_posted = false;

static void on_wifi_event(arduino_event_id_t event, arduino_event_info_t info) {
    if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
        s_link = true;
    } else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
        s_reason = info.wifi_sta_disconnected.reason;
        s_link = false;
    } else if (event == ARDUINO_EVENT_WIFI_STA_STOP) {
        s_link = false;
    }
}

// Leaves the network, or stops trying to join it, and keeps the radio from
// retrying.
static void drop_link(void) {
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false);
    s_link = false;  // the event says so too, but only later
}

void wifi_extern_poll(void) {
    // Only changes are posted. The radio retries a missing network every few
    // seconds, for as long as it is missing, and each try ends in a disconnect.
    const bool link = s_link;
    if (link != s_link_posted) {
        app_event_t ev = {};
        ev.type = APP_EVENT_NET_STATE;
        ev.net.connected = link;
        ev.net.rssi = link ? (int8_t)WiFi.RSSI() : 0;
        if (event_bus_post(&ev)) s_link_posted = link;  // queue full: next time round
    }

    if (s_try.state != WIFI_TRY_RUNNING) return;
    char on[33];
    wifi_current_ssid(on, sizeof(on));
    switch (wifi_attempt_step(&s_try, millis(), on, s_reason)) {
        case WIFI_TRY_CONNECTED:
            save_credentials(s_try.ssid, s_try.pass);
            wifi_attempt_done(&s_try);
            ESP_LOGI(TAG, "connected to %s", s_try.ssid);
            break;
        case WIFI_TRY_FAILED:
            wifi_attempt_done(&s_try);
            ESP_LOGW(TAG, "could not join %s (reason %u)", s_try.ssid, (unsigned)s_try.reason);
            drop_link();
            // The network that worked before this one was tried still does.
            if (!wifi_ap_is_running()) wifi_restore_saved();
            break;
        default:
            break;
    }
}

static void begin(const char* name, const char* password) {
    if (!s_events) {
        WiFi.onEvent(on_wifi_event);
        s_events = true;
    }
    if(wifi_ap_is_running()){
        wifi_ap_stop();
    }

    WiFi.disconnect(false);
    s_link = false;  // whatever comes up from here on is this network
    s_reason = 0;
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(name, password);
    ESP_LOGI(TAG, "connecting to %s", name);
}

void wifi_connect(const char* name, const char* password){
    if (!name || !name[0]) return;
    wifi_attempt_start(&s_try, name, password, millis());
    begin(s_try.ssid, s_try.pass);
}

wifi_try_t wifi_try_state(void) { return s_try.state; }

void wifi_try_clear(void) {
    if (s_try.state != WIFI_TRY_RUNNING) wifi_attempt_clear(&s_try);
}

void wifi_cancel(void){
    wifi_attempt_clear(&s_try);
    drop_link();
}

void wifi_forget(void){
    wifi_cancel();
    Preferences prefs;
    if (prefs.begin(WIFI_NAMESPACE, false)) {
        prefs.remove(WIFI_SSID);
        prefs.remove(WIFI_PASS);
        prefs.end();
    }
    ESP_LOGI(TAG, "saved network forgotten");
}

bool wifi_saved_ssid(char* out, size_t cap){
    if (!out || !cap) return false;
    out[0] = '\0';
    Preferences prefs;
    if (!prefs.begin(WIFI_NAMESPACE, true)) return false;
    String ssid = prefs.getString(WIFI_SSID, "");
    prefs.end();
    snprintf(out, cap, "%s", ssid.c_str());
    return out[0] != '\0';
}

bool wifi_current_ssid(char* out, size_t cap){
    if (!out || !cap) return false;
    out[0] = '\0';
    if (s_link) snprintf(out, cap, "%s", WiFi.SSID().c_str());
    return out[0] != '\0';
}

const char* wifi_fail_reason(void) { return wifi_attempt_why(s_try.reason); }

void wifi_disconnect(void){
    WiFi.disconnect(false);
    s_link = false;
    ESP_LOGI(TAG, "disconnected");
}

bool wifi_is_connected(void) { return s_link; }

void wifi_ip(char* out,  size_t cap){
    if(!cap) return;
    if(!wifi_is_connected()){
        out[0] = '\0';
        return;
    }
    snprintf(out, cap, "%s", WiFi.localIP().toString().c_str());
}

// save the wifi info so the next time it will connect automatically

static void save_credentials(const char* name, const char* password) {
    Preferences prefs;
    if (!prefs.begin(WIFI_NAMESPACE, false)) {
        ESP_LOGE(TAG, "could not open WiFi preferences");
        return;
    }
    prefs.putString(WIFI_SSID, name ? name : "");
    prefs.putString(WIFI_PASS, password ? password : "");
    prefs.end();
}

void wifi_restore_saved(void) {
    Preferences prefs;
    if (!prefs.begin(WIFI_NAMESPACE, true)) {
        ESP_LOGE(TAG, "could not open WiFi preferences");
        return;
    }

    String ssid = prefs.getString(WIFI_SSID, "");
    String password = prefs.getString(WIFI_PASS, "");
    prefs.end();

    if (ssid.length() == 0) {
        ESP_LOGI(TAG, "no saved WiFi network");
        return;
    }
    begin(ssid.c_str(), password.c_str());  // already saved: nothing pending
}


