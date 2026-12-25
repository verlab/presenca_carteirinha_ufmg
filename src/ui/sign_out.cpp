#include "ui/sign_out.h"

#include <lvgl.h>

#include "app/session.h"
#include "esp_timer.h"
#include "services/idle_service.h"
#include "services/wifi_ap.h"
#include "storage/attendance_store.h"
#include "ui/screen_manager.h"
#include "ui/screens/scr_class.h"
#include "ui/ui_state.h"

static constexpr uint32_t AUTO_LOCK_MS = 10 * 60 * 1000;
static constexpr uint32_t CHECK_MS = 10 * 1000;

bool ui_sign_out(void) {
    const bool open = attendance_is_open();
    if (open) {
        attendance_checkpoint(esp_timer_get_time());
        attendance_close();
    }
    session_set(nullptr);
    ui_state_set_user(nullptr);  // top bar back to the device name
    return open;
}

// Where nobody touching the device for ten minutes is normal: the gate and the
// charging screen (nobody is signed in there), the kiosk (which has its own exit
// gate), a live roll call (cards are tapped at the start and the end of a class,
// with an hour between them), and the WiFi file manager, which is used from a
// computer rather than this screen.
//
// An open attendance session is NOT enough by itself. The schedule opens one
// every class, so exempting it left Admin - password change, wipes - unlocked for
// as long as nobody closed it.
static bool may_sit_untouched(void) {
    switch (scr_mgr_current()) {
        case SCREEN_IDLE:
        case SCREEN_KIOSK:
        case SCREEN_CHARGING:
            return true;
        case SCREEN_CLASS:
            if (scr_class_showing_roll_call()) return true;
            break;
        default:
            break;
    }
    return wifi_ap_is_running();
}

static void auto_lock_cb(lv_timer_t*) {
    if (!session_active() || may_sit_untouched()) return;
    if (idle_elapsed_ms() < AUTO_LOCK_MS) return;
    ui_sign_out();
    scr_mgr_show(SCREEN_IDLE, nullptr);
}

void ui_auto_lock_init(void) { lv_timer_create(auto_lock_cb, CHECK_MS, nullptr); }
