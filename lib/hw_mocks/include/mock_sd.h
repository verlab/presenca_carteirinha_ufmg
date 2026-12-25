#pragma once

#include <stddef.h>

// Test-control surface of the in-memory SD card. The production code sees
// the same API as on the device (FS.h / SD_MMC.h in this mock library);
// tests use these helpers to seed card contents and inspect written files.
void mocksd_reset(void);                    // empty card, begin() succeeds
void mocksd_set_begin_result(bool ok);      // simulate missing/unreadable card
// Simulate a full card the way the device sees one: opens and File::write still
// report success, but nothing is stored, so the file does not grow - which is
// what storage/sd_write checks. With `only`, just the paths starting with it fail.
// Cleared by mocksd_reset().
void mocksd_set_card_full(bool full, const char* only = nullptr);
// Simulate a bad sector: reading this file ends halfway while its size is still
// reported in full, which is all File gives a caller to go by. nullptr clears it,
// and so does mocksd_reset().
void mocksd_set_unreadable(const char* path);
void mocksd_add_file(const char* path, const char* contents);  // + parent dirs
void mocksd_add_dir(const char* path);
bool mocksd_exists(const char* path);
size_t mocksd_file_size(const char* path);
// Copies up to cap bytes of the file into out; returns bytes copied.
size_t mocksd_read_file(const char* path, void* out, size_t cap);
