#!/usr/bin/env python3
"""Host-only Lane 4 parity tests (alvidaa_clock_12h + OLED idle clock drift)."""
import json
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent

HARNESS = r'''
#define FMTV_HOST_PBUFFER
#include "alvidaa/shell.hpp"
#include "alvidaa/vendor/picojson.h"
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

struct TextOp {
    int x, y, w, h;
    unsigned size;
    std::string text;
};

struct ImageOp {
    int x, y, w, h;
    uint32_t tint;
    std::string key;
};

struct RectOp {
    int x, y, w, h;
    uint32_t color;
};

struct GradOp {
    int x, y, w, h;
    uint32_t top, bottom;
};

static std::vector<TextOp> g_texts;
static std::vector<ImageOp> g_images;
static std::vector<RectOp> g_rects;
static std::vector<GradOp> g_grads;

static uint32_t u32(const unsigned char* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

extern "C" {
struct fmtv_raster { int dummy; };
fmtv_raster* fmtv_raster_open_fd(int) { return new fmtv_raster{1}; }
int fmtv_raster_images(fmtv_raster*, int) { return 0; }
void fmtv_raster_attach_window(fmtv_raster*, void*) {}
void fmtv_raster_attach_pbuffer(fmtv_raster*) {}
void fmtv_raster_detach_window(fmtv_raster*) {}
void fmtv_raster_close(fmtv_raster* r) { delete r; }
unsigned fmtv_raster_missing(const fmtv_raster*) { return 0; }
const uint32_t* fmtv_raster_host_pixels(const fmtv_raster*) { return nullptr; }
int fmtv_raster_draw(fmtv_raster*, const unsigned char* bytes, size_t size) {
    g_texts.clear();
    g_images.clear();
    g_rects.clear();
    g_grads.clear();
    assert(size >= 16 && std::memcmp(bytes, "FMTV2", 5) == 0);
    const unsigned count = u32(bytes + 8);
    size_t off = 16;
    for (unsigned i = 0; i < count; ++i) {
        assert(off + 32 <= size);
        unsigned op = u32(bytes + off);
        int x = int(u32(bytes + off + 4));
        int y = int(u32(bytes + off + 8));
        int w = int(u32(bytes + off + 12));
        int h = int(u32(bytes + off + 16));
        uint32_t color = u32(bytes + off + 20);
        unsigned sz = u32(bytes + off + 24);
        unsigned payload = u32(bytes + off + 28);
        off += 32;
        assert(off + payload <= size);
        if (op == 1) {
            g_rects.push_back(RectOp{x, y, w, h, color});
        } else if (op == 8 && payload == 4) {
            g_grads.push_back(GradOp{x, y, w, h, color, u32(bytes + off)});
        } else if (op == 2 || op == 6 || op == 7) {
            TextOp t;
            t.x = x; t.y = y; t.w = w; t.h = h; t.size = sz & 0xffffu;
            t.text.assign(reinterpret_cast<const char*>(bytes + off), payload);
            g_texts.push_back(t);
        } else if (op == 3) {
            ImageOp im;
            im.x = x; im.y = y; im.w = w; im.h = h; im.tint = color;
            im.key.assign(reinterpret_cast<const char*>(bytes + off), payload);
            g_images.push_back(im);
        }
        off += payload;
    }
    return 0;
}
}

using namespace alvidaa;

static void tap(Shell& ui, Key k, uint64_t& now) {
    now += 10;
    assert(ui.key(k, true, now));
    ui.key(k, false, now + 1);
}

static bool has_image(const std::string& key, uint32_t tint = 0) {
    for (const auto& im : g_images) {
        if (im.key == key && im.tint == tint) return true;
    }
    return false;
}

static bool has_text(const std::string& needle) {
    for (const auto& t : g_texts) {
        if (t.text == needle) return true;
    }
    return false;
}

static bool has_text_substr(const std::string& needle) {
    for (const auto& t : g_texts) {
        if (t.text.find(needle) != std::string::npos) return true;
    }
    return false;
}

static picojson::value read_prefs(const std::string& dir) {
    std::ifstream f(dir + "/alvidaa-prefs.json");
    picojson::value v;
    assert(picojson::parse(v, f).empty());
    return v;
}

int main(int argc, char** argv) {
    assert(argc == 3);
    setenv("TZ", "UTC", 1);
    tzset();

    const std::string assets_dir = argv[1];
    const std::string state_root = argv[2];

    // 1. Default 24-hour format, SettingsRoot toggle, persistence across restart,
    //    and exact 12h formatting (afternoon + midnight).
    {
        const std::string sdir = state_root + "/clock";
        assert(mkdir(sdir.c_str(), 0700) == 0);
        int afd = open(assets_dir.c_str(), O_RDONLY | O_DIRECTORY);
        int sfd = open(sdir.c_str(), O_RDONLY | O_DIRECTORY);
        assert(afd >= 0 && sfd >= 0);

        std::string spoken;
        Hooks hooks;
        hooks.context = &spoken;
        hooks.announce = [](void* ctx, const std::string& text) {
            *static_cast<std::string*>(ctx) = text;
        };

        // 2026-12-02 13:05:00 UTC
        const int64_t wall_pm = 1796216700000LL;
        // 2026-12-02 00:00:00 UTC
        const int64_t wall_midnight = 1796169600000LL;
        uint64_t now = 1000;

        {
            Shell ui(afd, sfd, hooks);
            ui.resume(now, wall_pm);
            assert(ui.catalog(R"({"apps":[{"id":"42","name":"Plex"}],"inputs":[{"id":"9","name":"HDMI 3","connected":true}]})"));
            assert(ui.render());
            assert(!g_texts.empty() && g_texts[0].text == "13:05");

            // Open Home settings: Down -> Shortcuts, Right x3 -> Home settings, Select.
            tap(ui, Down, now);
            tap(ui, Right, now); tap(ui, Right, now); tap(ui, Right, now);
            tap(ui, Select, now);
            // Rows without only-list: 0=auto, 1=apps, 2=inputs, 3=idle, 4=clock, 5=wallpaper, 6=boot_input, 7=recent, 8=groups.
            tap(ui, Down, now); tap(ui, Down, now); tap(ui, Down, now); tap(ui, Down, now);
            assert(spoken == "Clock format 24-hour");

            // Toggle with Select -> 12-hour
            tap(ui, Select, now);
            assert(spoken == "Clock format 12-hour");
            assert(read_prefs(sdir).get("alvidaa_clock_12h").get<bool>() == true);

            // Toggle with Right -> 24-hour, then Left -> 12-hour
            tap(ui, Right, now);
            assert(read_prefs(sdir).get("alvidaa_clock_12h").get<bool>() == false);
            tap(ui, Left, now);
            assert(read_prefs(sdir).get("alvidaa_clock_12h").get<bool>() == true);

            // Verify 12-hour rendering on Dock for 13:05 and 00:00.
            tap(ui, Home, now);
            assert(ui.render());
            assert(!g_texts.empty() && g_texts[0].text == "1:05 PM");

            now += 1000;
            ui.tick(now, wall_midnight);
            assert(ui.render());
            assert(!g_texts.empty() && g_texts[0].text == "12:00 AM");
        }

        // Persists across restart.
        {
            Shell ui(afd, sfd, hooks);
            ui.resume(now, wall_pm);
            assert(ui.catalog(R"({"apps":[],"inputs":[]})"));
            assert(ui.render());
            assert(!g_texts.empty() && g_texts[0].text == "1:05 PM");
        }

        close(afd); close(sfd);
    }

    // 2. Non-boolean alvidaa_clock_12h fails validation safely (read-only preserved mode).
    {
        const std::string sdir = state_root + "/invalid-clock";
        assert(mkdir(sdir.c_str(), 0700) == 0);
        std::ofstream(sdir + "/alvidaa-prefs.json") << R"({"alvidaa_clock_12h":"yes"})";
        assert(chmod((sdir + "/alvidaa-prefs.json").c_str(), 0600) == 0);
        int afd = open(assets_dir.c_str(), O_RDONLY | O_DIRECTORY);
        int sfd = open(sdir.c_str(), O_RDONLY | O_DIRECTORY);
        Shell ui(afd, sfd);
        assert(ui.status().find("Preferences could not be read") != std::string::npos);
        close(afd); close(sfd);
    }

    // 3. Burn-in-safe OLED idle clock drifts across 9 distinct bounded positions and resets on wake.
    {
        const std::string sdir = state_root + "/idle-drift";
        assert(mkdir(sdir.c_str(), 0700) == 0);
        std::ofstream(sdir + "/alvidaa-prefs.json") << R"({"alvidaa_idle_minutes":1,"alvidaa_clock_12h":true})";
        assert(chmod((sdir + "/alvidaa-prefs.json").c_str(), 0600) == 0);
        int afd = open(assets_dir.c_str(), O_RDONLY | O_DIRECTORY);
        int sfd = open(sdir.c_str(), O_RDONLY | O_DIRECTORY);

        Shell ui(afd, sfd);
        uint64_t now = 1000;
        int64_t wall = 1796216700000LL; // 13:05:00 UTC
        ui.resume(now, wall);
        assert(ui.catalog(R"({"apps":[],"inputs":[{"id":"9","name":"HDMI 3","connected":true}]})"));
        assert(ui.render());

        // Enter idle after 1 minute.
        now += 60000; wall += 60000;
        assert(ui.tick(now, wall));
        assert(ui.status().find("\"idle\":true") != std::string::npos);
        assert(ui.render());
        assert(g_texts.size() == 2);
        const std::pair<int, int> origin{g_texts[0].x, g_texts[0].y};
        assert(g_texts[0].text == "1:06 PM");

        std::set<std::pair<int, int>> positions;
        positions.insert(origin);
        for (int step = 1; step < 9; ++step) {
            now += 60000; wall += 60000;
            assert(ui.tick(now, wall));
            assert(ui.render());
            assert(g_texts.size() == 2);
            const auto& clk = g_texts[0];
            const auto& dt = g_texts[1];
            assert(clk.x >= 0 && clk.x + clk.w <= 1920);
            assert(clk.y >= 0 && clk.y + clk.h <= 1080);
            assert(dt.x >= 0 && dt.x + dt.w <= 1920);
            assert(dt.y >= 0 && dt.y + dt.h <= 1080);
            positions.insert({clk.x, clk.y});
        }
        assert(positions.size() == 9);

        // Next minute wraps cleanly back to origin.
        now += 60000; wall += 60000;
        assert(ui.tick(now, wall));
        assert(ui.render());
        assert(std::make_pair(g_texts[0].x, g_texts[0].y) == origin);

        // Wake key only wakes (stays on Dock) and resets drift step to origin on next idle.
        now += 60000; wall += 60000;
        assert(ui.tick(now, wall));
        assert(ui.render());
        assert(std::make_pair(g_texts[0].x, g_texts[0].y) != origin);
        tap(ui, Select, now);
        assert(ui.status().find("\"idle\":false") != std::string::npos);
        assert(ui.status().find("\"page\":0") != std::string::npos);

        now += 60000; wall += 60000;
        assert(ui.tick(now, wall));
        assert(ui.render());
        assert(std::make_pair(g_texts[0].x, g_texts[0].y) == origin);

        close(afd); close(sfd);
    }

    // 4. Curated gallery backdrops (Nordic Fjord -> Obsidian Waves -> Minimal Dark) + validation.
    {
        const std::string sdir = state_root + "/wallpaper";
        assert(mkdir(sdir.c_str(), 0700) == 0);
        int afd = open(assets_dir.c_str(), O_RDONLY | O_DIRECTORY);
        int sfd = open(sdir.c_str(), O_RDONLY | O_DIRECTORY);
        std::string spoken;
        Hooks hooks;
        hooks.context = &spoken;
        hooks.announce = [](void* ctx, const std::string& text) { *static_cast<std::string*>(ctx) = text; };
        uint64_t now = 1000;
        const int64_t wall = 1796216700000LL;
        {
            Shell ui(afd, sfd, hooks);
            ui.resume(now, wall);
            assert(ui.catalog(R"({"apps":[],"inputs":[{"id":"9","name":"HDMI 3","connected":true}]})"));
            assert(ui.render());
            assert(has_image("wallpaper_fjord"));

            tap(ui, Down, now);
            tap(ui, Right, now); tap(ui, Right, now); tap(ui, Right, now);
            tap(ui, Select, now);
            for (int i = 0; i < 5; ++i) tap(ui, Down, now);
            assert(spoken == "Backdrop Nordic Fjord");

            tap(ui, Select, now);
            assert(spoken == "Backdrop Obsidian Waves");
            assert(read_prefs(sdir).get("alvidaa_wallpaper").get<std::string>() == "waves");
            assert(ui.render());
            assert(has_image("wallpaper_waves"));

            tap(ui, Select, now);
            assert(spoken == "Backdrop Minimal Dark");
            assert(read_prefs(sdir).get("alvidaa_wallpaper").get<std::string>() == "minimal");
            assert(ui.render());
            assert(!has_image("wallpaper_fjord") && !has_image("wallpaper_waves"));

            tap(ui, Left, now);
            assert(spoken == "Backdrop Obsidian Waves");
            assert(read_prefs(sdir).get("alvidaa_wallpaper").get<std::string>() == "waves");
        }
        // Persists across restart.
        {
            Shell ui(afd, sfd, hooks);
            ui.resume(now, wall);
            assert(ui.catalog(R"({"apps":[],"inputs":[{"id":"9","name":"HDMI 3","connected":true}]})"));
            assert(ui.render());
            assert(has_image("wallpaper_waves"));
        }
        close(afd); close(sfd);

        // Invalid wallpaper rejected safely.
        const std::string bad = state_root + "/invalid-wall";
        assert(mkdir(bad.c_str(), 0700) == 0);
        std::ofstream(bad + "/alvidaa-prefs.json") << R"({"alvidaa_wallpaper":"neon"})";
        assert(chmod((bad + "/alvidaa-prefs.json").c_str(), 0600) == 0);
        afd = open(assets_dir.c_str(), O_RDONLY | O_DIRECTORY);
        sfd = open(bad.c_str(), O_RDONLY | O_DIRECTORY);
        Shell ui(afd, sfd);
        assert(ui.status().find("Preferences could not be read") != std::string::npos);
        close(afd); close(sfd);
    }

    // 5. All 16 studio hardware & door PNGs match Lane 3 rules (including custom label fallback to deviceName).
    {
        const std::string sdir = state_root + "/hw-art";
        assert(mkdir(sdir.c_str(), 0700) == 0);
        std::ofstream(sdir + "/alvidaa-prefs.json") << R"({"alvidaa_custom_names":{"p1":"Living Room"}})";
        assert(chmod((sdir + "/alvidaa-prefs.json").c_str(), 0600) == 0);
        int afd = open(assets_dir.c_str(), O_RDONLY | O_DIRECTORY);
        int sfd = open(sdir.c_str(), O_RDONLY | O_DIRECTORY);
        Shell ui(afd, sfd);
        uint64_t now = 1000;
        const int64_t wall = 1796216700000LL;
        ui.resume(now, wall);
        // Page 1 (6 inputs): ps5 (via deviceName fallback), switch, xbox, apple-tv, fire-tv (AFTMM), screen-share.
        // Page 2 (6 inputs): audio (eARC), pc (Mini PC), disc (Blu-ray), usb, av, tv.
        // Page 3 (1 input): hdmi fallback.
        const char* catalog = R"({"apps":[],"inputs":[
            {"id":"p1","name":"HDMI 1","deviceName":"PlayStation 5","connected":true},
            {"id":"p2","name":"Nintendo Switch","connected":false},
            {"id":"p3","name":"Xbox Series X","connected":false},
            {"id":"p4","name":"Apple TV 4K","connected":false},
            {"id":"p5","name":"AFTMM","connected":false},
            {"id":"p6","name":"Screen Sharing","connected":false},
            {"id":"p7","name":"HDMI 2 eARC","connected":false},
            {"id":"p8","name":"Mini PC","connected":false},
            {"id":"p9","name":"Blu-ray Player","connected":false},
            {"id":"p10","name":"USB Media","connected":false},
            {"id":"p11","name":"AV Input","connected":false},
            {"id":"p12","name":"Antenna TV","connected":false},
            {"id":"p13","name":"HDMI 4","connected":false}
        ]})";
        assert(ui.catalog(catalog));
        assert(ui.render());
        assert(has_image("hw_ps5") && has_image("hw_switch") && has_image("hw_xbox"));
        assert(has_image("hw_apple-tv") && has_image("hw_fire-tv") && has_image("hw_screen-share"));

        // Move to Dock page 2 (index 6).
        for (int i = 0; i < 6; ++i) tap(ui, Right, now);
        assert(ui.render());
        assert(has_image("hw_audio") && has_image("hw_pc") && has_image("hw_disc"));
        assert(has_image("hw_usb") && has_image("hw_av") && has_image("hw_tv"));

        // Move to Dock page 3 (index 12) for hdmi fallback.
        for (int i = 0; i < 6; ++i) tap(ui, Right, now);
        assert(ui.render());
        assert(has_image("hw_hdmi"));

        // Move down to Shortcuts (pan finishes after 350ms tick) -> verify all 3 door PNGs.
        tap(ui, Down, now);
        now += 350;
        ui.tick(now, wall);
        assert(ui.render());
        assert(has_image("hw_door-apps") && has_image("hw_door-settings") && has_image("hw_door-launcher"));
        close(afd); close(sfd);
    }

    // 6. Input management: alvidaa_hidden_inputs, alvidaa_input_order, and alvidaa_boot_input.
    {
        const std::string sdir = state_root + "/inputs-mgmt";
        assert(mkdir(sdir.c_str(), 0700) == 0);
        int afd = open(assets_dir.c_str(), O_RDONLY | O_DIRECTORY);
        int sfd = open(sdir.c_str(), O_RDONLY | O_DIRECTORY);

        struct Ctx { std::string spoken, switched; int switches = 0; } ctx;
        Hooks hooks;
        hooks.context = &ctx;
        hooks.announce = [](void* p, const std::string& text) { static_cast<Ctx*>(p)->spoken = text; };
        hooks.action = [](void* p, Action what, const std::string& id, bool) {
            if (what == Input) { auto* c = static_cast<Ctx*>(p); c->switched = id; ++c->switches; return true; }
            return false;
        };

        const char* catalog = R"({"apps":[],"inputs":[
            {"id":"HDMI1","name":"HDMI 1","connected":true},
            {"id":"HDMI2","name":"HDMI 2","connected":true},
            {"id":"HDMI3","name":"HDMI 3","connected":false}
        ]})";
        uint64_t now = 1000;
        const int64_t wall = 1796216700000LL;

        {
            Shell ui(afd, sfd, hooks);
            ui.resume(now, wall);
            assert(ui.catalog(catalog));
            assert(ui.status().find("\"inputs\":3") != std::string::npos);

            // Open SettingsRoot -> Inputs (index 2).
            tap(ui, Down, now);
            tap(ui, Right, now); tap(ui, Right, now); tap(ui, Right, now);
            tap(ui, Select, now);
            tap(ui, Down, now); tap(ui, Down, now); tap(ui, Select, now);
            assert(ui.status().find("\"page\":5") != std::string::npos);

            // Hide HDMI 1 with Right -> 2 visible inputs.
            tap(ui, Right, now);
            assert(ui.status().find("\"inputs\":2") != std::string::npos);
            assert(read_prefs(sdir).get("alvidaa_hidden_inputs").get<picojson::array>().size() == 1);

            // Hide HDMI 2 -> 1 visible input.
            tap(ui, Down, now); tap(ui, Right, now);
            assert(ui.status().find("\"inputs\":1") != std::string::npos);

            // Attempting to hide last visible input (HDMI 3) refuses with toast.
            tap(ui, Down, now); tap(ui, Right, now);
            assert(ui.status().find("\"inputs\":1") != std::string::npos);
            assert(ui.status().find("Keep at least one input") != std::string::npos);

            // Unhide HDMI 1 and HDMI 2 so we can reorder cleanly.
            tap(ui, Up, now); tap(ui, Right, now);
            tap(ui, Up, now); tap(ui, Right, now);
            assert(ui.status().find("\"inputs\":3") != std::string::npos);

            // Open Reorder inputs (row 3 after the 3 inputs).
            tap(ui, Down, now); tap(ui, Down, now); tap(ui, Down, now);
            assert(ctx.spoken == "Reorder inputs Default");
            tap(ui, Select, now);
            assert(ui.status().find("\"page\":12") != std::string::npos);

            // Move HDMI 1 down twice -> order becomes HDMI2, HDMI3, HDMI1.
            tap(ui, Right, now);
            tap(ui, Right, now);
            auto order = read_prefs(sdir).get("alvidaa_input_order").get<picojson::array>();
            assert(order.size() == 3);
            assert(order[0].get<std::string>() == "HDMI2");
            assert(order[1].get<std::string>() == "HDMI3");
            assert(order[2].get<std::string>() == "HDMI1");

            // saveView / restoreView collapses SettingsInputOrder cleanly to SettingsInputs.
            assert(ui.saveView(sfd));
            tap(ui, Home, now);
            assert(ui.restoreView(sfd));
            assert(ui.status().find("\"page\":5") != std::string::npos);

            // Back to SettingsRoot -> set Default boot input (index 6) to first ordered input (HDMI2).
            tap(ui, Back, now);
            for (int i = 0; i < 6; ++i) tap(ui, Down, now);
            assert(ctx.spoken == "Default boot input Off");
            tap(ui, Select, now);
            assert(ctx.spoken == "Default boot input HDMI 2");
            assert(read_prefs(sdir).get("alvidaa_boot_input").get<std::string>() == "HDMI2");

            // Verify BOOT badge renders on Dock (after pan animation finishes).
            tap(ui, Home, now);
            now += 350;
            ui.tick(now, wall);
            assert(ui.render());
            assert(has_text("BOOT"));

            // Also verify Reset order clears alvidaa_input_order.
            tap(ui, Down, now);
            tap(ui, Right, now); tap(ui, Right, now); tap(ui, Right, now);
            tap(ui, Select, now);
            tap(ui, Down, now); tap(ui, Down, now); tap(ui, Select, now);
            tap(ui, Down, now); tap(ui, Down, now); tap(ui, Down, now);
            assert(ctx.spoken == "Reorder inputs Custom");
            tap(ui, Select, now);
            tap(ui, Down, now); tap(ui, Down, now); tap(ui, Down, now);
            assert(ctx.spoken == "Reset order ");
            tap(ui, Select, now);
            assert(read_prefs(sdir).get("alvidaa_input_order").get<picojson::array>().empty());
        }

        // Fresh boot with alvidaa_boot_input=HDMI2 + 2 live inputs + auto_switch=false -> arms 3s switch to HDMI2.
        {
            Shell ui(afd, sfd, hooks);
            now = 5000;
            ui.resume(now, wall);
            assert(ui.catalog(catalog));
            assert(ctx.switches == 0);
            // Before 3000ms: not switched yet.
            ui.tick(now + 2999, wall + 2999);
            assert(ctx.switches == 0);
            // At 3000ms: switches to HDMI2.
            ui.tick(now + 3000, wall + 3000);
            assert(ctx.switches == 1 && ctx.switched == "HDMI2");
        }

        // Any key cancels pending boot-input switch.
        {
            Shell ui(afd, sfd, hooks);
            now = 10000;
            ui.resume(now, wall);
            assert(ui.catalog(catalog));
            tap(ui, Down, now);
            assert(ui.status().find("Auto-switch cancelled") != std::string::npos);
            ui.tick(now + 5000, wall + 5000);
            assert(ctx.switches == 1);
        }

        close(afd); close(sfd);
    }

    // 7. Temporary stock TV Settings escape hatch row in TVSettings Categories.
    {
        const std::string sdir = state_root + "/stock-settings";
        assert(mkdir(sdir.c_str(), 0700) == 0);
        int afd = open(assets_dir.c_str(), O_RDONLY | O_DIRECTORY);
        int sfd = open(sdir.c_str(), O_RDONLY | O_DIRECTORY);

        struct Ctx {
            std::string spoken, actionId;
            Action actionKind = Launch;
            bool actionPhysical = false;
            bool allow = false;
            int calls = 0;
        } ctx;
        Hooks hooks;
        hooks.context = &ctx;
        hooks.announce = [](void* p, const std::string& text) { static_cast<Ctx*>(p)->spoken = text; };
        hooks.action = [](void* p, Action what, const std::string& id, bool physical) {
            auto* c = static_cast<Ctx*>(p);
            c->actionKind = what;
            c->actionId = id;
            c->actionPhysical = physical;
            ++c->calls;
            return c->allow;
        };

        uint64_t now = 1000;
        const int64_t wall = 1796216700000LL;
        {
            Shell ui(afd, sfd, hooks);
            ui.resume(now, wall);
            assert(ui.catalog(R"({"apps":[],"inputs":[{"id":"HDMI1","name":"HDMI 1","connected":true}]})"));

            // Dock -> Shortcuts -> TV settings (index 1 when 0 favorites).
            tap(ui, Down, now);
            tap(ui, Right, now);
            tap(ui, Select, now);
            assert(ui.status().find("\"page\":7") != std::string::npos);

            // Existing 9 native categories (0..8) stay intact; row 9 is stock TV Settings escape hatch.
            for (int i = 0; i < 9; ++i) tap(ui, Down, now);
            assert(ctx.spoken.find("Open stock TV Settings (temporary)") != std::string::npos);

            // When refused, displays a clear toast and stays in TVSettings.
            ctx.allow = false;
            tap(ui, Select, now);
            assert(ctx.calls == 1 && ctx.actionKind == Settings && ctx.actionId == "stock-settings" && ctx.actionPhysical);
            assert(ui.status().find("Stock TV Settings handoff is unavailable") != std::string::npos);

            // When allowed, dispatches Action::Settings with "stock-settings" and physical=true.
            ctx.allow = true;
            tap(ui, Select, now);
            assert(ctx.calls == 2 && ctx.actionKind == Settings && ctx.actionId == "stock-settings" && ctx.actionPhysical);
        }

        // navigationOnly mode blocks all free key input and escape hatch dispatch.
        {
            Hooks navHooks = hooks;
            navHooks.navigationOnly = true;
            Shell navUi(afd, sfd, navHooks);
            navUi.resume(now, wall);
            assert(navUi.catalog(R"({"apps":[],"inputs":[{"id":"HDMI1","name":"HDMI 1","connected":false}]})"));
            assert(!navUi.key(Down, true, now));
            assert(ctx.calls == 2);
        }

        close(afd); close(sfd);
    }

    // 8. UX polish: Apps ambient brand tinting, smooth scroll & focus easing, and SettingsFavoriteOrder.
    {
        const std::string sdir = state_root + "/ux-polish";
        assert(mkdir(sdir.c_str(), 0700) == 0);
        int afd = open(assets_dir.c_str(), O_RDONLY | O_DIRECTORY);
        int sfd = open(sdir.c_str(), O_RDONLY | O_DIRECTORY);

        struct Ctx { std::string spoken; } ctx;
        Hooks hooks;
        hooks.context = &ctx;
        hooks.announce = [](void* p, const std::string& text) { static_cast<Ctx*>(p)->spoken = text; };

        // Build a 35-app catalog (5 rows of 7) including expanded global/AU brand names.
        std::string apps_json = "[";
        const char* names[] = {"Netflix", "Twitch", "Stan", "Jellyfin", "Kayo", "7plus", "SBS On Demand"};
        for (int i = 0; i < 35; ++i) {
            if (i) apps_json += ",";
            std::string nm = i < 7 ? std::string(names[i]) : ("App " + std::to_string(i + 1));
            apps_json += "{\"id\":\"app" + std::to_string(i) + "\",\"name\":\"" + nm + "\",\"launchable\":true}";
        }
        apps_json += "]";
        const std::string catalog = "{\"apps\":" + apps_json +
            ",\"inputs\":[{\"id\":\"HDMI1\",\"name\":\"HDMI 1\",\"connected\":true},{\"id\":\"HDMI2\",\"name\":\"HDMI 2\",\"connected\":false}]}";

        uint64_t now = 1000;
        const int64_t wall = 1796216700000LL;
        Shell ui(afd, sfd, hooks);
        ui.resume(now, wall);
        assert(ui.catalog(catalog));

        // Open Apps (Dock -> Shortcuts -> Apps).
        tap(ui, Down, now);
        tap(ui, Select, now);
        assert(ui.status().find("\"page\":2") != std::string::npos);

        // Focused app 0 = Netflix (0xb20710): verify Apps ambient gradient tint matches Netflix RGB.
        assert(ui.render());
        auto find_ambient_rgb = [&]() -> uint32_t {
            for (const auto& g : g_grads) {
                if (g.x == 64 && g.y == 64 && g.w == 1792 && g.h == 420 && g.bottom == 0x00000000) {
                    return g.top & 0xffffffu;
                }
            }
            return 0u;
        };
        auto find_focus_bar_x = [&]() -> int {
            for (const auto& r : g_rects) {
                if (r.h == 3 && r.w == 152 && r.color == 0xfff8fafc) return r.x;
            }
            return -1;
        };
        assert(find_ambient_rgb() == 0xb20710u);
        const int bar0 = find_focus_bar_x();
        assert(bar0 == 140);

        // Move Right to Twitch (0x9146ff): verify brand tint updates and focus bar eases smoothly over 130ms.
        tap(ui, Right, now);
        assert(ui.render());
        assert(find_ambient_rgb() == 0x9146ffu);
        // Right after moving, focus bar begins gliding from bar0 toward 140 + 248 = 388.
        assert(find_focus_bar_x() == bar0);
        assert(ui.tick(now + 65, wall + 65));
        assert(ui.render());
        const int bar_mid = find_focus_bar_x();
        assert(bar_mid > bar0 && bar_mid < bar0 + 248);
        assert(ui.tick(now + 135, wall + 135));
        assert(ui.render());
        assert(find_focus_bar_x() == bar0 + 248);

        // Move Right to Stan (0x0072ff) and verify expanded AU brand tint.
        now += 200;
        tap(ui, Right, now);
        assert(ui.render());
        assert(find_ambient_rgb() == 0x0072ffu);

        // Smooth vertical scroll easing: jump down 4 rows so target scroll > 0.
        now += 200;
        tap(ui, Down, now);
        tap(ui, Down, now);
        tap(ui, Down, now);
        tap(ui, Down, now);
        assert(ui.render());
        auto find_focused_app_y = [&]() -> int {
            for (const auto& t : g_texts) {
                if (t.text == "App 31") return t.y;
            }
            return -1;
        };
        // Mid-scroll (90ms of 180ms): tick marks dirty and scrolls smoothly; settled at 185ms.
        assert(ui.tick(now + 90, wall + 90));
        assert(ui.render());
        const int y_mid = find_focused_app_y();
        assert(ui.tick(now + 185, wall + 185));
        assert(ui.render());
        const int y_end = find_focused_app_y();
        assert(y_end >= 208 && y_end < 952);
        // Before settling, row 4 was either still scrolled off-screen (-1) or lower down (y_mid > y_end).
        assert(y_mid == -1 || y_mid > y_end);

        // Favorites reordering (SettingsApps -> Reorder favorites -> SettingsFavoriteOrder).
        now += 300;
        tap(ui, Back, now); // Shortcuts
        tap(ui, Right, now); tap(ui, Right, now); // Home settings
        tap(ui, Select, now); // SettingsRoot
        tap(ui, Down, now); tap(ui, Select, now); // SettingsApps
        assert(ui.status().find("\"page\":4") != std::string::npos);

        // Pin Netflix (app0), Twitch (app1), Stan (app2).
        tap(ui, Right, now);
        tap(ui, Down, now); tap(ui, Right, now);
        tap(ui, Down, now); tap(ui, Right, now);
        auto favs_before = read_prefs(sdir).get("alvidaa_favorites").get<picojson::array>();
        assert(favs_before.size() == 3);
        assert(favs_before[0].get<std::string>() == "app0");
        assert(favs_before[1].get<std::string>() == "app1");
        assert(favs_before[2].get<std::string>() == "app2");

        // Navigate to the bottom of SettingsApps -> "Reorder favorites".
        for (int i = 0; i < 40; ++i) tap(ui, Down, now);
        assert(ctx.spoken == "Reorder favorites 3 pinned");
        tap(ui, Select, now);
        assert(ui.status().find("\"page\":13") != std::string::npos);

        // Move app0 right twice -> order becomes app1, app2, app0.
        tap(ui, Right, now);
        tap(ui, Right, now);
        auto favs_after = read_prefs(sdir).get("alvidaa_favorites").get<picojson::array>();
        assert(favs_after.size() == 3);
        assert(favs_after[0].get<std::string>() == "app1");
        assert(favs_after[1].get<std::string>() == "app2");
        assert(favs_after[2].get<std::string>() == "app0");

        // saveView / restoreView collapses SettingsFavoriteOrder cleanly to SettingsApps (page 4).
        assert(ui.saveView(sfd));
        tap(ui, Home, now);
        assert(ui.restoreView(sfd));
        assert(ui.status().find("\"page\":4") != std::string::npos);

        close(afd); close(sfd);
    }

    // 7) Sideloaded apps management: hidden when 0 native apps, shown when present,
    //    detail page (16) with metadata + View last log (17) + Remove confirmation (15),
    //    saveView collapses pages 14/15/16/17 to SettingsRoot (3).
    {
        struct RemoveCtx {
            std::string spoken;
            Action last_action = Launch;
            std::string last_id;
            bool last_physical = false;
            int calls = 0;
        } ctx;
        const std::string sdir = state_root + "/s_sideload";
        assert(mkdir(sdir.c_str(), 0700) == 0);
        int afd = open(assets_dir.c_str(), O_RDONLY | O_DIRECTORY);
        int sfd = open(sdir.c_str(), O_RDONLY | O_DIRECTORY);
        assert(afd >= 0 && sfd >= 0);

        Hooks hooks;
        hooks.context = &ctx;
        hooks.announce = [](void* p, const std::string& t) { static_cast<RemoveCtx*>(p)->spoken = t; };
        hooks.action = [](void* p, Action a, const std::string& id, bool phys) {
            auto* c = static_cast<RemoveCtx*>(p);
            c->last_action = a;
            c->last_id = id;
            c->last_physical = phys;
            c->calls++;
            return true;
        };
        Shell ui(afd, sfd, hooks);
        uint64_t now = 10000;
        const int64_t wall = 1796216700000LL;
        ui.resume(now, wall);
        const std::string cat_none =
            "{\"apps\":[{\"id\":\"42\",\"name\":\"Plex\",\"launchable\":true}],"
            "\"inputs\":[{\"id\":\"HDMI1\",\"name\":\"HDMI 1\",\"connected\":true}]}";
        assert(ui.catalog(cat_none));
        // Open Home settings and verify last row is App groups (no Sideloaded apps row).
        tap(ui, Down, now); tap(ui, Right, now); tap(ui, Right, now); tap(ui, Select, now);
        for (int i = 0; i < 20; ++i) tap(ui, Down, now);
        assert(ctx.spoken == "App groups 0");

        // Reload catalog with two native_* apps -> Sideloaded apps row appears.
        const std::string cat_two =
            "{\"apps\":[{\"id\":\"42\",\"name\":\"Plex\",\"launchable\":true},"
            "{\"id\":\"native_alpha\",\"name\":\"Alpha\",\"launchable\":true,\"runAs\":\"ui\",\"homeKey\":\"sigterm\"},"
            "{\"id\":\"native_beta\",\"name\":\"Beta\",\"launchable\":true,\"runAs\":\"root\",\"homeKey\":\"ignore\"}],"
            "\"inputs\":[{\"id\":\"HDMI1\",\"name\":\"HDMI 1\",\"connected\":true}]}";
        assert(ui.catalog(cat_two));
        tap(ui, Down, now);
        assert(ctx.spoken == "Sideloaded apps 2 installed");

        // Enter SettingsSideloaded -> page 14, lists Alpha then Beta.
        tap(ui, Select, now);
        assert(ui.status().find("\"page\":14") != std::string::npos);
        assert(ctx.spoken == "Alpha alpha");

        // Select Alpha -> SettingsNativeApp (page 16) showing metadata subtitle and View last log / Remove rows.
        tap(ui, Select, now);
        assert(ui.status().find("\"page\":16") != std::string::npos);
        assert(ctx.spoken == "View last log app-alpha.log");
        assert(ui.render());
        assert(has_text_substr("runAs: ui"));
        assert(has_text_substr("homeKey: sigterm"));

        // Select View last log -> dispatches Action::ViewNativeAppLog("native_alpha", physical=true), enters page 17.
        tap(ui, Select, now);
        assert(ctx.calls == 1);
        assert(ctx.last_action == ViewNativeAppLog);
        assert(ctx.last_id == "native_alpha");
        assert(ctx.last_physical);
        assert(ui.status().find("\"page\":17") != std::string::npos);
        assert(ui.render());
        assert(has_text("Loading log..."));
        assert(ui.saveView(sfd));

        // Publish a 20-line sanitized log JSON and notify Shell -> auto-scrolls to bottom (Lines 7–20 of 20).
        {
            std::string json = "{\"version\":1,\"id\":\"alpha\",\"exists\":true,\"lines\":[";
            for (int i = 1; i <= 20; ++i) {
                if (i > 1) json += ",";
                json += "\"line-" + std::to_string(i) + "\"";
            }
            json += "]}";
            std::ofstream out(sdir + "/native-app-log.json");
            out << json;
        }
        ui.nativeLogReady("alpha", "ok", now += 100);
        assert(ui.render());
        assert(has_text("line-20"));
        assert(has_text_substr("Lines 7"));
        // Scroll Up by 1 line -> shows line-6 through line-19.
        tap(ui, Up, now);
        assert(ui.render());
        assert(has_text("line-6"));
        // Empty and failed statuses render clearly.
        ui.nativeLogReady("alpha", "empty", now += 100);
        assert(ui.render());
        assert(has_text_substr("No log output yet"));
        ui.nativeLogReady("alpha", "failed", now += 100);
        assert(ui.render());
        assert(has_text("Could not read app log."));

        // Back from log viewer returns to SettingsNativeApp (page 16, row 0).
        tap(ui, Back, now);
        assert(ui.status().find("\"page\":16") != std::string::npos);

        // Move to Remove Alpha (row 1) -> SettingsRemoveNativeApp (page 15), Cancel returns to page 16.
        tap(ui, Down, now);
        tap(ui, Select, now);
        assert(ui.status().find("\"page\":15") != std::string::npos);
        tap(ui, Select, now); // Cancel (row 0)
        assert(ui.status().find("\"page\":16") != std::string::npos);
        assert(ctx.calls == 1);

        // Confirm removal of Alpha -> dispatches Action::RemoveNativeApp("native_alpha", physical=true).
        tap(ui, Select, now); // Already focused on row 1 (Remove Alpha) after Cancel
        tap(ui, Down, now);
        tap(ui, Select, now);
        assert(ctx.calls == 2);
        assert(ctx.last_action == RemoveNativeApp);
        assert(ctx.last_id == "native_alpha");
        assert(ctx.last_physical);
        assert(ui.status().find("\"page\":14") != std::string::npos);

        // Catalog updates without native_alpha -> Beta remains; removing Beta returns to SettingsRoot.
        const std::string cat_one =
            "{\"apps\":[{\"id\":\"42\",\"name\":\"Plex\",\"launchable\":true},"
            "{\"id\":\"native_beta\",\"name\":\"Beta\",\"launchable\":true,\"runAs\":\"root\",\"homeKey\":\"ignore\"}],"
            "\"inputs\":[{\"id\":\"HDMI1\",\"name\":\"HDMI 1\",\"connected\":true}]}";
        assert(ui.catalog(cat_one));
        tap(ui, Select, now); // Beta detail page (16)
        assert(ui.status().find("\"page\":16") != std::string::npos);
        tap(ui, Down, now);   // Remove Beta
        tap(ui, Select, now); // Confirm page (15)
        tap(ui, Down, now);   // Confirm row
        tap(ui, Select, now); // Remove last app -> SettingsRoot (3)
        assert(ctx.calls == 3);
        assert(ctx.last_action == RemoveNativeApp);
        assert(ctx.last_id == "native_beta");
        assert(ui.status().find("\"page\":3") != std::string::npos);

        // Saved view from page 17 restores safely to SettingsRoot (page 3).
        assert(ui.restoreView(sfd));
        assert(ui.status().find("\"page\":3") != std::string::npos);

        close(afd); close(sfd);
    }

    std::cout << "parity tests passed\n";
    return 0;
}
'''


class NativeParityTests(unittest.TestCase):
    def test_clock_12h_and_idle_drift(self):
        with tempfile.TemporaryDirectory(prefix='native-parity-') as directory:
            root = Path(directory)
            harness = root / 'parity_tests.cpp'
            harness.write_text(HARNESS, encoding='utf-8')
            binary = root / 'parity_tests'
            subprocess.run(
                [
                    'c++', '-std=c++11', '-O1', '-Wall', '-Wextra', '-Werror',
                    '-D_POSIX_C_SOURCE=200809L',
                    '-I' + str(HERE),
                    str(HERE / 'alvidaa/shell.cpp'),
                    str(harness),
                    '-o', str(binary),
                ],
                check=True,
                timeout=60,
            )
            assets = root / 'assets'
            state = root / 'state'
            assets.mkdir(mode=0o700)
            state.mkdir(mode=0o700)
            result = subprocess.run(
                [str(binary), str(assets), str(state)],
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn('parity tests passed', result.stdout)

    def test_lane3_assets_generated_and_bounded(self):
        with tempfile.TemporaryDirectory(prefix='lane3-assets-') as directory:
            assets = Path(directory) / 'assets'
            subprocess.run(
                [
                    'node', '-e',
                    f'require({json.dumps(str(HERE / "alvidaa/assets.cjs"))}).prepareAssets({json.dumps(str(assets))});',
                ],
                check=True,
                timeout=60,
            )
            expected = [
                'wallpaper_fjord.rgba',
                'wallpaper_waves.rgba',
                'hw_apple-tv.rgba',
                'hw_audio.rgba',
                'hw_av.rgba',
                'hw_disc.rgba',
                'hw_door-apps.rgba',
                'hw_door-launcher.rgba',
                'hw_door-settings.rgba',
                'hw_fire-tv.rgba',
                'hw_hdmi.rgba',
                'hw_pc.rgba',
                'hw_ps5.rgba',
                'hw_screen-share.rgba',
                'hw_switch.rgba',
                'hw_tv.rgba',
                'hw_usb.rgba',
                'hw_xbox.rgba',
            ]
            rgba_total = 0
            for name in expected:
                path = assets / name
                self.assertTrue(path.is_file(), f'missing asset: {name}')
                magic = path.read_bytes()[:4]
                self.assertIn(magic, (b'FRA1', b'FRA2'), f'unexpected header in {name}: {magic!r}')
                rgba_total += path.stat().st_size
            # All 18 Lane 3 assets compressed must stay comfortably under 3 MiB.
            self.assertLess(rgba_total, 3 * 1024 * 1024)

    def test_native_app_starter_host_build(self):
        builder = HERE / 'examples/native-app-starter/build.py'
        self.assertTrue(builder.is_file())
        with tempfile.TemporaryDirectory(prefix='starter-build-') as directory:
            out_dir = Path(directory) / 'starter'
            result = subprocess.run(
                ['python3', str(builder), '--cc', 'cc', '--output', str(out_dir)],
                capture_output=True,
                text=True,
                timeout=60,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue((out_dir / 'bin' / 'starter').is_file())
            manifest = json.loads((out_dir / 'app.json').read_text(encoding='utf-8'))
            self.assertEqual(manifest['id'], 'starter')
            self.assertEqual(manifest['exec'], 'bin/starter')
            self.assertEqual(manifest['icon'], 'icon.png')
            self.assertTrue((out_dir / 'icon.png').is_file())


if __name__ == '__main__':
    unittest.main()
