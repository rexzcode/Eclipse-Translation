// Makes the Mac's description of a keyboard ("uchr") from the keyboard chosen in Windows, so no Apple layout file is
// needed and every Windows layout works. Dead keys give their own character.
#include <windows.h>
#include <string.h>
#include "keyboard_layout.h"

enum { TABLES = 7, KEYS = 128 };

typedef struct {
    uint16_t format, version;
    uint32_t feature_offset, type_count;
    uint32_t first_type, last_type, modifiers_offset, characters_offset, states_offset, terminators_offset, sequences_offset;
    uint16_t modifiers_format, default_table;
    uint32_t modifiers_count;
    uint8_t table_for_modifiers[256];
    uint16_t characters_format, table_size;
    uint32_t table_count, table_offsets[TABLES];
    uint16_t characters[TABLES][KEYS];
} Layout;

// Tables: plain, shift, caps lock, both, option, option and shift, control.
static uint8_t choose_table(int modifiers) {
    int shift = modifiers & 0x22, caps = modifiers & 0x04, option = modifiers & 0x48, control = modifiers & 0x90;
    if (control) {
        return 6;
    }
    if (option) {
        return shift ? 5 : 4;
    }
    return (uint8_t)((shift ? 1 : 0) + (caps ? 2 : 0));
}

static uint16_t character_for(HKL keyboard, int windows_key, int table) {
    BYTE keys[256] = {0};
    WCHAR text[8] = {0};
    if (table == 6) {
        return windows_key >= 'A' && windows_key <= 'Z' ? (uint16_t)(windows_key - 'A' + 1) : 0xFFFF;
    }
    if (table == 1 || table == 3 || table == 5) {
        keys[VK_SHIFT] = keys[VK_LSHIFT] = 0x80;
    }
    if (table == 2 || table == 3) {
        keys[VK_CAPITAL] = 1;
    }
    if (table >= 4) {
        keys[VK_CONTROL] = keys[VK_MENU] = keys[VK_LCONTROL] = keys[VK_RMENU] = 0x80;
    }
    UINT scan = MapVirtualKeyExW((UINT)windows_key, MAPVK_VK_TO_VSC, keyboard);
    int count = ToUnicodeEx((UINT)windows_key, scan, keys, text, 8, 4, keyboard);  // 4: leave the real keyboard alone
    // Values from 0x4000 up mean something else in this format.
    return (count == 1 || count < 0) && text[0] && text[0] < 0x4000 ? text[0] : 0xFFFF;
}

size_t make_keyboard_layout(void *keyboard, void *out, size_t capacity) {
    static const struct {
        uint8_t key;
        uint16_t character;
    } fixed[] = {{36, 13}, {48, 9}, {49, 32}, {51, 8}, {53, 27}, {76, 3}, {115, 1}, {116, 11}, {117, 127}, {119, 4}, {121, 12}, {123, 28}, {124, 29}, {125, 31}, {126, 30}};
    if (capacity < sizeof(Layout)) {
        return 0;
    }
    Layout *layout = out;
    memset(layout, 0, sizeof *layout);
    layout->format = 0x1002;
    layout->type_count = 1;
    layout->modifiers_offset = offsetof(Layout, modifiers_format);
    layout->characters_offset = offsetof(Layout, characters_format);
    layout->modifiers_format = 0x3001;
    layout->modifiers_count = 256;
    for (int i = 0; i < 256; i++) {
        layout->table_for_modifiers[i] = choose_table(i);
    }
    layout->characters_format = 0x4001;
    layout->table_size = KEYS;
    layout->table_count = TABLES;
    memset(layout->characters, 0xFF, sizeof layout->characters);
    for (int table = 0; table < TABLES; table++) {
        layout->table_offsets[table] = (uint32_t)(offsetof(Layout, characters) + table * sizeof layout->characters[0]);
        for (int windows_key = 1; windows_key < 255; windows_key++) {
            int mac_key = mac_key_from_windows(windows_key);
            if (mac_key >= 0 && mac_key < KEYS && layout->characters[table][mac_key] == 0xFFFF) {
                layout->characters[table][mac_key] = character_for(keyboard, windows_key, table);
            }
        }
        for (size_t i = 0; i < sizeof fixed / sizeof fixed[0]; i++) {
            layout->characters[table][fixed[i].key] = fixed[i].character;
        }
    }
    return sizeof *layout;
}
