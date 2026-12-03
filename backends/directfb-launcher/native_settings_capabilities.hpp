// SPDX-License-Identifier: MIT
#pragma once
#include "native_settings_contracts.hpp"
#include <vector>

namespace native_settings {

// Declarative VIDAA runtime capability & enum choice catalog.
// Shared across models/generations: per-TV availability and valid options are
// determined dynamically at runtime from live kilby.sl2.* key existence,
// capability flags, feature vectors, and reported [min, max] bounds.
struct CapabilityGate {
    const char* key;
    int minValue;
    bool defaultIfAbsent;
    bool hideWhenOne;
};

struct ChoiceRule {
    int value;
    const char* label;
    const char* gateKey;
    bool defaultIfAbsent;
    bool hideWhenOne;
};

inline const CapabilityGate* contractCapabilityGate(Contract id) {
    static const CapabilityGate kLocalDimming{"kilby.sl2.i32.video.local.dimming.supported", 1, false, false};
    static const CapabilityGate kLowBlueLight{"kilby.sl2.i32.video.low.blue.light.flag", 1, false, false};
    static const CapabilityGate kInstantGameResponse{"kilby.sl2.i32.video.instant.game.response.supported", 1, false, false};
    static const CapabilityGate kOverscan{"kilby.sl2.i32.video.overscan.supported", 1, true, false};
    static const CapabilityGate kColourSpace{"kilby.sl2.i32.video.color.space.supported", 1, true, false};
    static const CapabilityGate kGamma{"kilby.sl2.i32.video.gamma.supported", 1, true, false};
    static const CapabilityGate kHeadphone{"kilby.sl2.i32.sound.headphone.supported", 1, true, false};
    static const CapabilityGate kHdmiEarc{"kilby.sl2.i32.cec.earc.support", 1, true, false};
    static const CapabilityGate kDtsAudio{"kilby.sl2.i32.sound.dts.cert.ver", 1, true, false};
    static const CapabilityGate kTtsSupport{"kilby.sl2.i32.app.setting.tts.support", 1, true, false};
    switch (id) {
    case Contract::LocalDimming: return &kLocalDimming;
    case Contract::LowBlueLight: return &kLowBlueLight;
    case Contract::InstantGameResponse: return &kInstantGameResponse;
    case Contract::Overscan: return &kOverscan;
    case Contract::ColourSpace: return &kColourSpace;
    case Contract::Gamma: return &kGamma;
    case Contract::HeadphoneVolume: return &kHeadphone;
    case Contract::HdmiEarc: return &kHdmiEarc;
    case Contract::SurroundSound:
    case Contract::DialogClarity:
    case Contract::BassBoost:
    case Contract::TruVolume:
        return &kDtsAudio;
    case Contract::VoiceGuide:
    case Contract::VoiceRate:
    case Contract::VoicePitch:
    case Contract::VoiceVolume:
        return &kTtsSupport;
    default:
        return nullptr;
    }
}

// Returns required networking capability mode (1 = Ethernet, 2 = Wi-Fi, 0 = none).
inline int contractNetworkModeRequirement(Contract id) {
    switch (id) {
    case Contract::WiredDhcp:
    case Contract::WiredStatic:
        return 1;
    case Contract::NetworkScan:
    case Contract::WirelessMode:
    case Contract::WifiConnect:
        return 2;
    default:
        return 0;
    }
}

inline bool contractRequiresBluetooth(Contract id) {
    return id == Contract::Bluetooth || id == Contract::BluetoothEnable ||
           id == Contract::BluetoothDisable || id == Contract::BluetoothSelect ||
           id == Contract::BluetoothDelete;
}

inline std::vector<ChoiceRule> pictureModeChoiceRules(int hdr, bool dolbyIq) {
    if (hdr == 0) {
        return {
            {1, "Standard", nullptr, true, false},
            {0, "Dynamic", nullptr, true, false},
            {3, "Cinema Day", nullptr, true, false},
            {2, "Cinema Night", nullptr, true, false},
            {9, "Filmmaker", "kilby.sl2.i32.video.filmmaker.mode.supported", true, false},
            {5, "Sports", nullptr, true, false},
            {4, "Game", nullptr, true, false},
            {10, "PC", "kilby.sl2.i32.video.pc.mode.support.flag", true, false},
        };
    }
    if (hdr == 1) {
        return {
            {1, "HDR Standard", nullptr, true, false},
            {0, "HDR Dynamic", nullptr, true, false},
            {3, "HDR Day", nullptr, true, false},
            {2, "HDR Night", nullptr, true, false},
            {9, "Filmmaker", "kilby.sl2.i32.video.filmmaker.mode.supported", true, false},
            {5, "HDR Sports", nullptr, true, false},
            {4, "HDR Game", nullptr, true, false},
            {11, "IMAX Cinema", "kilby.sl2.i32.video.imax.mode.support.flag", true, false},
        };
    }
    if (hdr == 2) {
        return {
            {3, dolbyIq ? "Dolby Vision IQ" : "Dolby Vision Bright", nullptr, true, false},
            {2, "Dolby Vision Dark", "kilby.sl2.i32.video.dolby.dark.ui.hide.flag", true, true},
            {1, "Dolby Vision Custom", nullptr, true, false},
            {9, "Filmmaker", "kilby.sl2.i32.video.filmmaker.mode.supported", true, false},
            {4, "Dolby Vision Game", nullptr, true, false},
        };
    }
    if (hdr == 3) {
        return {
            {1, "HDR10+ Standard", nullptr, true, false},
            {0, "HDR10+ Dynamic", nullptr, true, false},
            {3, "HDR10+ Cinema", nullptr, true, false},
            {9, "Filmmaker", "kilby.sl2.i32.video.filmmaker.mode.supported", true, false},
            {4, "HDR10+ Game", nullptr, true, false},
        };
    }
    return {};
}

inline std::vector<ChoiceRule> scalarChoiceRules(Contract id, int variantFlag = 0) {
    switch (id) {
    case Contract::SoundMode:
        return {{0,"Standard",nullptr,true,false},{1,"Speech",nullptr,true,false},{2,"Late Night",nullptr,true,false},{3,"Music",nullptr,true,false},{4,"Theatre",nullptr,true,false},{5,"Sports",nullptr,true,false}};
    case Contract::ColourTemperature:
        return {{0,"Cool",nullptr,true,false},{1,"Standard",nullptr,true,false},{2,"Warm1",nullptr,true,false},{3,"Warm2",nullptr,true,false}};
    case Contract::AspectRatio:
        return {{13,"Auto",nullptr,true,false},{0,"16:9",nullptr,true,false},{1,"4:3",nullptr,true,false},{12,"Movie Zoom",nullptr,true,false},{3,"Dot to Dot",nullptr,true,false},{15,"21:9",nullptr,true,false}};
    case Contract::AdaptiveContrast:
    case Contract::NoiseReduction:
    case Contract::DigitalNoiseReduction:
    case Contract::LocalDimming:
    case Contract::InstantGameResponse:
        return {{0,"Off",nullptr,true,false},{1,"Low",nullptr,true,false},{2,"Medium",nullptr,true,false},{3,"High",nullptr,true,false}};
    case Contract::ColourSpace:
        return {{0,"Auto",nullptr,true,false},{1,"Native",nullptr,true,false},{2,"BT.709",nullptr,true,false},{3,"DCI-P3",nullptr,true,false},{4,"BT.2020",nullptr,true,false},{5,"Adobe RGB",nullptr,true,false}};
    case Contract::Gamma:
        if (variantFlag == 1) {
            return {{0,"2.0",nullptr,true,false},{1,"2.2",nullptr,true,false},{2,"2.4",nullptr,true,false},{3,"BT.1886",nullptr,true,false}};
        }
        return {{4,"1.8",nullptr,true,false},{5,"1.9",nullptr,true,false},{0,"2.0",nullptr,true,false},{6,"2.1",nullptr,true,false},{1,"2.2",nullptr,true,false},{7,"2.3",nullptr,true,false},{2,"2.4",nullptr,true,false},{8,"2.5",nullptr,true,false},{9,"2.6",nullptr,true,false},{3,"BT.1886",nullptr,true,false}};
    case Contract::LowBlueLight:
        if (variantFlag == 1) {
            return {{0,"Off",nullptr,true,false},{1,"On",nullptr,true,false},{2,"Auto",nullptr,true,false}};
        }
        return {{0,"Off",nullptr,true,false},{1,"Low",nullptr,true,false},{2,"Medium",nullptr,true,false},{3,"High",nullptr,true,false},{4,"Very High",nullptr,true,false}};
    case Contract::Overscan:
    case Contract::GameMode:
    case Contract::SurroundSound:
    case Contract::DialogClarity:
    case Contract::BassBoost:
    case Contract::TruVolume:
    case Contract::HdmiEarc:
    case Contract::CecControl:
    case Contract::CecAutoPowerOff:
    case Contract::CecAutoPowerOn:
    case Contract::TvAutoPowerOn:
    case Contract::SubtitleEnabled:
    case Contract::HighContrast:
    case Contract::VoiceGuide:
    case Contract::TimeZoneSync:
        return {{0,"Off",nullptr,true,false},{1,"On",nullptr,true,false}};
    case Contract::DigitalAudioOut:
        return {
            {3, "Auto", nullptr, true, false},
            {1, "Pass Through", nullptr, true, false},
            {2, "PCM", nullptr, true, false},
            {4, "Dolby Digital", nullptr, true, false},
            {5, "Dolby Digital Plus", nullptr, true, false},
            {6, "DTS Surround", "kilby.sl2.i32.sound.dts.cert.ver", true, false},
        };
    case Contract::Subtitles:
        return {{0,"Off",nullptr,true,false},{1,"Subtitle",nullptr,true,false},{2,"Hard of Hearing",nullptr,true,false}};
    case Contract::AudioDescriptionMix:
        return {{0,"Main Max",nullptr,true,false},{1,"Main louder",nullptr,true,false},{2,"Equal",nullptr,true,false},{3,"Voiceover louder",nullptr,true,false},{4,"Voiceover Max",nullptr,true,false}};
    case Contract::VoiceRate:
        return {{0,"Very Slow",nullptr,true,false},{1,"Slow",nullptr,true,false},{2,"Normal",nullptr,true,false},{3,"Fast",nullptr,true,false},{4,"Very Fast",nullptr,true,false}};
    case Contract::TimeFormat:
        return {{0,"12-hour",nullptr,true,false},{1,"24-hour",nullptr,true,false}};
    case Contract::DateFormat:
        return {{0,"MM/dd/yyyy",nullptr,true,false},{1,"dd/MM/yyyy",nullptr,true,false},{2,"yyyy/MM/dd",nullptr,true,false}};
    case Contract::AutoSleep:
        return {{0,"Off",nullptr,true,false},{1,"3 hours",nullptr,true,false},{2,"4 hours",nullptr,true,false}};
    default:
        return {};
    }
}

}
