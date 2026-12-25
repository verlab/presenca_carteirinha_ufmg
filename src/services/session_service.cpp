#include "services/rtc_service.h"
#include "services/session_service.h"
#include "app/event_bus.h"
#include "app/roster.h"
#include "app/session.h"
#include "app/session_guard.h"
#include "esp_timer.h"
#include "services/roster_service.h"
#include "storage/attendance_store.h"
#include "esp32-hal-log.h"
#include <stdio.h>
#include <string.h>

static constexpr int64_t PERIOD_US = 30000000LL;
static const char* TAG = "session";

// The session that was open at the last poll, whoever opened it. When it is gone
// it was closed (or replaced by another), and must stay closed: see
// app/session_guard.h.
static char s_open_dir[sizeof(((class_rec_t*)0)->dir)] = "";
static char s_open_date[12] = "";
static int64_t s_next_us = 0;

static void watch_for_a_close(void) {
    const bool open = attendance_is_open();
    if(open && strcmp(s_open_dir, attendance_dir()) == 0 &&
       strcmp(s_open_date, attendance_date()) == 0) return;
    if(!open && !s_open_dir[0]) return;
    if(s_open_dir[0]) session_guard_note(s_open_dir, s_open_date);
    snprintf(s_open_dir, sizeof(s_open_dir), "%s", open ? attendance_dir() : "");
    snprintf(s_open_date, sizeof(s_open_date), "%s", open ? attendance_date() : "");
}

// Whether the open session is one of its class's scheduled times, right now.
static bool open_session_is_current(const char* today, int wd, int h_min) {
    if(strcmp(attendance_date(), today) != 0) return false;
    for(int i = 0; i < roster_class_count(); i++){
        const class_rec_t* c = roster_class_at(i);
        if(!c || strcmp(c->dir, attendance_dir()) != 0) continue;
        for(int j = 0; j < c->session_count; j++){
            const session_t* w = &c->sessions[j];
            if(w->weekday == wd && h_min >= w->start_min && h_min <= w->end_min) return true;
        }
    }
    return false;
}

// checks all classes for a session that should be open now, and opens it if so
static void check_classes() {
    if(!set_rtc()) return;
    if(roster_get_status() != ROSTER_OK) return;  // no schedules to go by

    rtc_time_t time = rtc_now();
    int wd = rtc_weekday();
    int h_min = time.hour * 60 + time.minute;
    
    char today[11];
    snprintf(today, sizeof(today), "%04d-%02d-%02d", time.year, time.month, time.day);

    if(attendance_is_open()) {
        // One session at a time, so one nobody came to would keep every later
        // class from opening. With nobody signed in no tap can be recorded in
        // it (that takes the roll call or the kiosk), so once its time is over
        // there is nothing to lose by closing it.
        if(session_active() || open_session_is_current(today, wd, h_min)) return;
        ESP_LOGI(TAG, "closing the unattended session of %s (%s)", attendance_dir(),
                 attendance_date());
        attendance_close();
        watch_for_a_close();
    }

    for(int i = 0; i < roster_class_count(); i++){
        const class_rec_t* c = roster_class_at(i);
        // NULL while the roster is not loaded (a failed reload keeps the count).
        if(!c) return;
        for(int j = 0; j < c->session_count; j++){
            const session_t* w = &c->sessions[j];
            if(w-> weekday != wd) continue;
            if(h_min < w->start_min || h_min > w->end_min) continue;
            // Already held today: either it has records on the card, or it was
            // open earlier and somebody closed it.
            if(session_guard_has(c->dir, today)) continue;
            if(attendance_session_exists(c->dir, today)) continue;

            if(attendance_open(c->dir, today, esp_timer_get_time())) {
                ESP_LOGI(TAG, "rtc opened session for class %s", c->code);
                app_event_t ev = {};
                ev.type = APP_EVENT_SESSION_OPENED;
                snprintf(ev.session.class_dir, sizeof(ev.session.class_dir), "%s", c->dir);
                event_bus_post(&ev);
            }
            return;
            
        }
    }

}

// Runs on the LVGL thread (main.cpp loop()), never on a task of its own: the
// attendance store and the roster are unlocked and LVGL-thread only, and opening
// a session reads the SD card.
void session_service_poll(void) {
    watch_for_a_close();  // every time: two string compares
    int64_t now = esp_timer_get_time();
    if (now < s_next_us) return;
    s_next_us = now + PERIOD_US;
    check_classes();
}

bool session_service_init(void) {
    s_next_us = 0;  // first check on the first poll
    return true;
}
