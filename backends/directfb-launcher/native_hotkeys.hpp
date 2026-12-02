// SPDX-License-Identifier: MIT
// Remote control hotkey table for VIDAA / DirectFB launcher sessions.
// Symbols are explicit DirectFB hex values verified against 55A7KAU live
// remote captures (fmtv-20261202T100325Z) and /usr/local/etc/apm/application-config-eu-au.ini.
#pragma once
#include <cstdint>

namespace native_hotkeys {

enum class Kind : int {
    None = 0,
    Source,
    Settings,
    Picture,
    Sound,
    VolumeUp,
    VolumeDown,
    Mute,
    App,
};

struct Hotkey {
    Kind kind;
    const char* app_id;
    const char* name;
    constexpr Hotkey(Kind k = Kind::None, const char* id = nullptr, const char* label = nullptr)
        : kind(k), app_id(id), name(label) {}
};

// DirectFB DIEF_REPEAT bit observed in live 55A7KAU key holds (flags = 761 | 0x400 = 1785).
static constexpr int kRepeatFlag = 0x400;

inline bool repeats(Kind kind) {
    return kind == Kind::VolumeUp || kind == Kind::VolumeDown;
}

inline bool wakes_from_source(Kind kind) {
    return kind == Kind::Source || kind == Kind::Settings ||
           kind == Kind::Picture || kind == Kind::Sound || kind == Kind::App;
}

inline const char* kind_name(Kind kind) {
    switch (kind) {
    case Kind::Source: return "source";
    case Kind::Settings: return "settings";
    case Kind::Picture: return "picture";
    case Kind::Sound: return "sound";
    case Kind::VolumeUp: return "volume-up";
    case Kind::VolumeDown: return "volume-down";
    case Kind::Mute: return "mute";
    case Kind::App: return "app";
    case Kind::None:
    default: return "none";
    }
}

inline Hotkey lookup(int key_symbol) {
    switch (key_symbol) {
    // Navigation, input and TV settings hotkeys.
    case 0xF068: return {Kind::Source, nullptr, "Source"};        // DIKS_SOURCE
    case 0xF012: return {Kind::Settings, nullptr, "Settings"};    // DIKS_MENU
    case 0xF0B7: return {Kind::Settings, nullptr, "Settings"};    // DIKS_SETTINGS
    case 0xF063: return {Kind::Settings, nullptr, "Settings"};    // DIKS_SETUP
    case 0xF06F: return {Kind::Picture, nullptr, "Picture"};      // DIKS_PICTURE
    case 0xF0BE: return {Kind::Sound, nullptr, "Sound"};          // DIKS_SOUND

    // Audio hotkeys (internal speakers; CEC/eARC audio is handled via CECVolKey).
    case 0xF04C: return {Kind::VolumeUp, nullptr, "Volume +"};    // DIKS_VOLUME_UP
    case 0xF04D: return {Kind::VolumeDown, nullptr, "Volume -"};  // DIKS_VOLUME_DOWN
    case 0xF04E: return {Kind::Mute, nullptr, "Mute"};            // DIKS_MUTE

    // Dedicated app hotkeys ([appHotkey] in application-config-eu-au.ini + live 55A7KAU capture).
    case 0xF081: return {Kind::App, "1", "Netflix"};
    case 0xF099: return {Kind::App, "2", "Prime Video"};
    case 0xF082: return {Kind::App, "3", "YouTube"};
    case 0xF0D9: return {Kind::App, "3", "YouTube Music"};
    case 0xF0BB: return {Kind::App, "16", "Browser"};
    case 0xF0DD: return {Kind::App, "38", "YouTube Kids"};
    case 0xFA1E: return {Kind::App, "42", "Plex"};
    case 0xF0E0: return {Kind::App, "47", "Deezer"};
    case 0xFA09: return {Kind::App, "101", "Stan"};
    case 0xF098: return {Kind::App, "164", "App Store"};
    case 0xFB14: return {Kind::App, "164", "App Store"};
    case 0xF0CD: return {Kind::App, "169", "Freeview Play"};
    case 0xF0D7: return {Kind::App, "184", "VIDAA Free"};
    case 0xF0DC: return {Kind::App, "185", "VIDAA Art"};
    case 0xF0DF: return {Kind::App, "193", "YouTube TV"};
    case 0xFA03: return {Kind::App, "216", "Tubi"};
    case 0xFA0A: return {Kind::App, "225", "ABC iview"};
    case 0xFA7E: return {Kind::App, "233", "Kidoodle"};
    case 0xFA7C: return {Kind::App, "284", "VIDAA+"};
    case 0xFA16: return {Kind::App, "291", "Kayo"};
    case 0xFA1A: return {Kind::App, "295", "Disney+"};
    case 0xFA3A: return {Kind::App, "334", "Paramount+"};
    case 0xFB0E: return {Kind::App, "351", "Apple TV+"};
    case 0xFB0A: return {Kind::App, "1456", "Binge"};
    case 0xFB38: return {Kind::App, "2372", "Crunchyroll"};
    case 0xFB2F: return {Kind::App, "2378", "Max"};
    default: return {};
    }
}

}  // namespace native_hotkeys
