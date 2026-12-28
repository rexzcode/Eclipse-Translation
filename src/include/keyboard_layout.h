#pragma once
#include <stddef.h>
#include <stdint.h>

int mac_key_from_windows(int windows_key);
// Writes the Mac description of a Windows keyboard (an HKL) and returns its size, or 0 when there is no room.
size_t make_keyboard_layout(void *keyboard, void *out, size_t capacity);
