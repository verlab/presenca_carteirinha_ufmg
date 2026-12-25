#pragma once

#include <FS.h>
#include <stddef.h>
#include <stdint.h>

// Writes that know whether they reached the card.
//
// File::write() cannot tell: it is a buffered fwrite, so a line shorter than
// the buffer always reports success, and the write that really fails happens
// inside close(), which returns nothing. On a full card every append therefore
// "succeeded" - and a kiosk went on showing a green "Checked in" for presences
// that were never stored. These flush and then ask the filesystem how long the
// file is, which is the only answer that comes from the card.

// Appends `len` bytes to `f` and confirms them. The file must have no unflushed
// writes before the call. Close `f` afterwards either way.
bool sd_write_all(File& f, const uint8_t* data, size_t len);

// For a file written in pieces: flushes it and confirms it is now `size` bytes
// long. The pieces' own write() results still have to be checked.
bool sd_write_confirm(File& f, size_t size);
