# Tests

Host-side (native) unit tests: the application logic compiles and runs on
your development machine, with every piece of hardware behind a mock. No
device, no SD card, no wiring needed.

## Running

```sh
pio test -e native              # run all suites
pio test -e native -v           # verbose (per-assert output)
pio test -e native -f "native/test_roster"   # one suite
```

Requires PlatformIO with the `native` platform (auto-installed on first run)
and a host C++ toolchain.

`pio run` / device flashing is unaffected: the mock library is excluded from
the `esp32p4` env (`lib_ignore = hw_mocks`, and the lib is marked
native-only).

## Suites

25 suites, 364 cases. This table is the only place those numbers are recorded —
other docs link here rather than restating them.

| Suite | Cases | Covers |
|---|--:|---|
| `native/test_roster` | 51 | `students.json` / `class.json` validation and the exact on-screen error messages; unsafe student ids and class folder names; weekly sessions with either professor field; enroll; clear-uids; card-id fingerprinting; authored-avatar index; no memory for the lists |
| `native/test_auth_config` | 36 | `config.json` parsing, UID→teacher lookup, password write + length floor, statuses, blank-card bootstrap, credential conversion + idempotency, accounts with neither email nor card |
| `native/test_sd_tree` | 19 | recursive delete, in-place rename, whole-card wipe sparing `config.json`, wipe progress |
| `native/test_attendance` | 37 | session JSONL fold, date listing (newest kept when capped), read-only absence tally, timed (arrival + confirm) taps, arrival checkpoints + power-failure resume, write-failure reporting and recovery, torn last line, unreadable session, wipe progress |
| `native/test_ustar` | 15 | tar reading and the import path whitelist |
| `native/test_atomic_file` | 12 | crash-safe file replacement: recovery from an interrupted write, full-card failure leaves the original |
| `native/test_crypto` | 19 | SHA-256 / HMAC-SHA256 against FIPS 180-2 + RFC 4231 vectors; keyed UID and password fingerprints |
| `native/test_core` | 14 | `uid_normalize`, login session, battery voltage→percent curve, charging threshold |
| `native/test_device_prefs` | 15 | Admin brightness / beep volume: clamp, JSON, `/settings.json` load/save |
| `native/test_photo_fit` | 11 | aspect-preserving avatar scale/size arithmetic |
| `native/test_card_gate` | 16 | RFID tap decisions: confirm-before-accept, multi-card detection |
| `native/test_pw_throttle` | 9 | wrong-password lockout, counted apart for the idle gate and the kiosk exit: free tries, doubling, cap, reset, decay, tick wrap; kiosk guesses never reach the idle gate |
| `native/test_session_guard` | 5 | classes a professor closed today are not reopened by the schedule |
| `native/test_wifi_attempt` | 7 | joining a WiFi network: success only on that network, when a refusal counts, timeout, failure wording, password wiped |
| `native/test_text` | 16 | names with accents: search and roll-call order ignore them, long names are cut between letters, damaged text |
| `native/test_class_stats` | 9 | turma breakdown shared by the class and stats screens |
| `native/test_export` | 11 | CSV export: FREQ tallying, overwrite, open session left untouched, absence count with a skipped date, unreadable session and full card reported, per-date progress |
| `native/test_import` | 10 | `config.tar` staging, validation, apply and rollback, stage-by-stage progress |
| `native/test_class_update` | 20 | adding students and photos from an `update.tar`: what is kept, who is reported missing, turma changes, bad and mistaken archives refused whole, full card and repeat, open session, hand-over between the web server and the UI |
| `native/test_photo` | 8 | photo capture pipeline: JPEG write, BMP fallback, file numbering, buffer resize between frames |
| `native/test_battery_log` | 6 | drain-log CSV header and append behaviour |
| `native/test_checkin` | 5 | check-in photo path and per-day counter |
| `native/test_backup` | 5 | pre-import snapshot of the authored files |
| `native/test_rfid` | 5 | fake card taps → `CARD_SCANNED` events, UID clamping |
| `native/test_event_bus` | 3 | event bus FIFO semantics and full-queue drop policy |

## How the hardware is mocked

All mocks live in `lib/hw_mocks/` and substitute the ESP-IDF / Arduino
headers at compile time — production sources are compiled **unmodified**:

- **SD card** — `FS.h` / `SD_MMC.h` back onto an in-memory filesystem.
  Tests seed card contents with `mocksd_add_file("/config.json", "...")`,
  simulate a missing/unreadable card with `mocksd_set_begin_result(false)`,
  simulate a full one with `mocksd_set_card_full(true)` (opens and writes still
  report success, as the buffered real ones do, but the file does not grow; an
  optional path prefix limits it), simulate a bad sector with
  `mocksd_set_unreadable(path)` (reads end halfway), and
  inspect files the code wrote with `mocksd_read_file()`.
- **RFID reader** — `mock_pn532_reader.cpp` implements
  `rfid/pn532_reader.h`; `mock_pn532_tap(uid, len)` "presents a card" by
  firing the same callback the real reader task uses.
- **Camera / photo** — a synthetic RGB565 frame is pushed through
  `photo_store_capture()`; the mock `driver/jpeg_encode.h` "encoder" emits a
  recognizable fake JPEG, and the test asserts on the bytes written to the
  mock SD (including the BMP fallback's real header).
- **FreeRTOS** — queues/mutexes/tasks are pthread-backed
  (`mock_freertos.cpp`), so service background tasks genuinely run as
  threads. `mock_freertos_set_delay_scale(n)` stretches `vTaskDelay`, which
  suites use to park the services' retry loops during a test run.
- **`esp_timer`** — `esp_timer_get_time()` reads the host monotonic clock. It
  exists only so code that logs elapsed times still compiles here; no test
  asserts on a duration.

## Conventions / gotchas

- Each suite is one binary (`test/native/test_<name>/main.cpp`) with its own
  `main()` running Unity. Static state persists **within** a suite, so a few
  tests are order-dependent and say so in a comment — notably the
  "no SD card" scenarios must run first because `sd_card_mount()` latches.
- Tests assert through public APIs only (service status/getters, events,
  files on the mock card) — no reaching into internals.
- What's deliberately *not* covered natively: LVGL screens/UI, display/touch
  drivers, the PN532/I2C/I2S driver glue, and `main.cpp` wiring. Those need
  the device. On-target smoke tests could be added under `test/embedded/` —
  the `esp32p4` env is already filtered to it — but that directory does not
  exist yet.

## Adding a test

1. New case in an existing suite: add a `static void test_x(void)` and a
   `RUN_TEST(test_x)` line.
2. New suite: create `test/native/test_<name>/main.cpp` with `setUp`,
   `tearDown`, and `main()`; it is picked up automatically.
3. New production code: if it touches new hardware APIs, add the smallest
   possible mock header to `lib/hw_mocks/include/` and (if needed) a control
   function in a `mock_*.h`.
