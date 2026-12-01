#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Host parity, invalidation, cache-cap, ASan/UBSan, and benchmark suite for fmtv/raster.c."""

import argparse
import json
import os
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO_ROOT = HERE.parents[1]

REF_WRAPPER_C = r'''
#define fmtv_raster_open ref_fmtv_raster_open
#define fmtv_raster_open_fd ref_fmtv_raster_open_fd
#define fmtv_raster_images ref_fmtv_raster_images
#define fmtv_raster_close ref_fmtv_raster_close
#define fmtv_raster_draw ref_fmtv_raster_draw
#define fmtv_raster_pixels ref_fmtv_raster_pixels
#define fmtv_raster_revision ref_fmtv_raster_revision
#define fmtv_raster_missing ref_fmtv_raster_missing
#include "ref_raster.c"
'''

TEST_HARNESS_CPP = r'''
#include "alvidaa/shell.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

extern "C" {
#include "fmtv/raster.h"

struct fmtv_raster_stats {
    size_t raw_bytes;
    unsigned raw_entries;
    size_t scaled_bytes;
    unsigned scaled_entries;
    size_t glyph_bytes;
    unsigned glyph_entries;
    size_t shape_bytes;
    unsigned shape_entries;
    unsigned last_dirty_count;
    uint64_t last_dirty_area;
};
void fmtv_raster_test_stats(const struct fmtv_raster *r, struct fmtv_raster_stats *out);

struct fmtv_raster *__real_fmtv_raster_open_fd(int assets);
int __real_fmtv_raster_images(struct fmtv_raster *r, int directory);
void __real_fmtv_raster_close(struct fmtv_raster *r);
int __real_fmtv_raster_draw(struct fmtv_raster *r, const unsigned char *data, size_t length);

#ifdef HAVE_REF_RASTER
struct fmtv_raster *ref_fmtv_raster_open_fd(int assets);
int ref_fmtv_raster_images(struct fmtv_raster *r, int directory);
void ref_fmtv_raster_close(struct fmtv_raster *r);
int ref_fmtv_raster_draw(struct fmtv_raster *r, const unsigned char *data, size_t length);
const uint32_t *ref_fmtv_raster_pixels(const struct fmtv_raster *r);
unsigned ref_fmtv_raster_revision(const struct fmtv_raster *r);
unsigned ref_fmtv_raster_missing(const struct fmtv_raster *r);
#endif
}

static const size_t FRAME_BYTES = 1920u * 1080u * 4u;

struct Monitor {
    bool wrap_active = false;
    bool verify_parity = true;
    struct fmtv_raster *tracked = nullptr;
    struct fmtv_raster *ref = nullptr;
    int assets_fd = -1;
    int images_fd = -1;
    unsigned frames = 0;
};

static Monitor g_mon;

static void check_fresh_and_ref(const struct fmtv_raster *r, const unsigned char *data, size_t length,
                                int assets_fd, int images_fd, const std::string &prev_lang,
                                struct fmtv_raster *ref_r, const char *label) {
    struct fmtv_raster *fresh = __real_fmtv_raster_open_fd(assets_fd);
    assert(fresh != nullptr);
    if (images_fd >= 0) {
        assert(__real_fmtv_raster_images(fresh, images_fd) == 0);
    }
    if (!prev_lang.empty()) {
        std::vector<unsigned char> lang_frame(16 + 32 + prev_lang.size(), 0);
        memcpy(lang_frame.data(), "FMTV2\0\0\0", 8);
        auto put32 = [&](size_t off, uint32_t v) {
            for (int i = 0; i < 4; i++) lang_frame[off + i] = static_cast<unsigned char>((v >> (8 * i)) & 255);
        };
        put32(8, 1);
        put32(12, 0);
        put32(16, 4);
        put32(28, 1);
        put32(32, 1);
        put32(44, static_cast<uint32_t>(prev_lang.size()));
        memcpy(lang_frame.data() + 48, prev_lang.data(), prev_lang.size());
        assert(__real_fmtv_raster_draw(fresh, lang_frame.data(), lang_frame.size()) == 0);
    }
    int frc = __real_fmtv_raster_draw(fresh, data, length);
    if (frc != 0) {
        std::fprintf(stderr, "Fresh draw failed (%d) at %s\n", frc, label);
        std::abort();
    }
    if (memcmp(fmtv_raster_pixels(r), fmtv_raster_pixels(fresh), FRAME_BYTES) != 0) {
        std::fprintf(stderr, "Fresh pixel mismatch at %s (rev=%u)\n", label, fmtv_raster_revision(r));
        std::abort();
    }
    if (fmtv_raster_revision(r) != fmtv_raster_revision(fresh)) {
        std::fprintf(stderr, "Fresh revision mismatch at %s: %u vs %u\n",
                     label, fmtv_raster_revision(r), fmtv_raster_revision(fresh));
        std::abort();
    }
    if (fmtv_raster_missing(r) != fmtv_raster_missing(fresh)) {
        std::fprintf(stderr, "Fresh missingGlyphs mismatch at %s: %u vs %u\n",
                     label, fmtv_raster_missing(r), fmtv_raster_missing(fresh));
        std::abort();
    }
    __real_fmtv_raster_close(fresh);

#ifdef HAVE_REF_RASTER
    if (ref_r) {
        int rrc = ref_fmtv_raster_draw(ref_r, data, length);
        if (rrc != 0) {
            std::fprintf(stderr, "Ref draw failed (%d) at %s\n", rrc, label);
            std::abort();
        }
        if (memcmp(fmtv_raster_pixels(r), ref_fmtv_raster_pixels(ref_r), FRAME_BYTES) != 0) {
            std::fprintf(stderr, "Ref pixel mismatch at %s (rev=%u)\n", label, fmtv_raster_revision(r));
            std::abort();
        }
        if (fmtv_raster_revision(r) != ref_fmtv_raster_revision(ref_r)) {
            std::fprintf(stderr, "Ref revision mismatch at %s: %u vs %u\n",
                         label, fmtv_raster_revision(r), ref_fmtv_raster_revision(ref_r));
            std::abort();
        }
        if (fmtv_raster_missing(r) != ref_fmtv_raster_missing(ref_r)) {
            std::fprintf(stderr, "Ref missingGlyphs mismatch at %s: %u vs %u\n",
                         label, fmtv_raster_missing(r), ref_fmtv_raster_missing(ref_r));
            std::abort();
        }
    }
#else
    (void)ref_r;
#endif
}

extern "C" {
struct fmtv_raster *__wrap_fmtv_raster_open_fd(int assets) {
    struct fmtv_raster *r = __real_fmtv_raster_open_fd(assets);
    if (g_mon.wrap_active && r) {
        g_mon.tracked = r;
        g_mon.assets_fd = fcntl(assets, F_DUPFD_CLOEXEC, 3);
        assert(g_mon.assets_fd >= 0);
        g_mon.images_fd = -1;
#ifdef HAVE_REF_RASTER
        g_mon.ref = ref_fmtv_raster_open_fd(assets);
        assert(g_mon.ref != nullptr);
#endif
    }
    return r;
}

int __wrap_fmtv_raster_images(struct fmtv_raster *r, int directory) {
    int rc = __real_fmtv_raster_images(r, directory);
    if (g_mon.wrap_active && r == g_mon.tracked && rc == 0) {
        if (g_mon.images_fd >= 0) close(g_mon.images_fd);
        g_mon.images_fd = fcntl(directory, F_DUPFD_CLOEXEC, 3);
        assert(g_mon.images_fd >= 0);
#ifdef HAVE_REF_RASTER
        assert(ref_fmtv_raster_images(g_mon.ref, directory) == 0);
#endif
    }
    return rc;
}

void __wrap_fmtv_raster_close(struct fmtv_raster *r) {
    if (g_mon.wrap_active && r == g_mon.tracked) {
#ifdef HAVE_REF_RASTER
        if (g_mon.ref) {
            ref_fmtv_raster_close(g_mon.ref);
            g_mon.ref = nullptr;
        }
#endif
        if (g_mon.assets_fd >= 0) { close(g_mon.assets_fd); g_mon.assets_fd = -1; }
        if (g_mon.images_fd >= 0) { close(g_mon.images_fd); g_mon.images_fd = -1; }
        g_mon.tracked = nullptr;
    }
    __real_fmtv_raster_close(r);
}

int __wrap_fmtv_raster_draw(struct fmtv_raster *r, const unsigned char *data, size_t length) {
    int rc = __real_fmtv_raster_draw(r, data, length);
    if (g_mon.wrap_active && r == g_mon.tracked && g_mon.verify_parity) {
        assert(rc == 0);
        char label[64];
        std::snprintf(label, sizeof label, "shell-frame-%u", g_mon.frames);
        check_fresh_and_ref(r, data, length, g_mon.assets_fd, g_mon.images_fd, "", g_mon.ref, label);
        g_mon.frames++;
    }
    return rc;
}
}

struct FMTV2Builder {
    std::vector<unsigned char> bytes;
    uint32_t count = 0;

    FMTV2Builder() { reset(); }

    void reset() {
        bytes.assign(16, 0);
        memcpy(bytes.data(), "FMTV2\0\0\0", 8);
        count = 0;
    }

    void word(uint32_t v) {
        for (int i = 0; i < 4; i++) {
            bytes.push_back(static_cast<unsigned char>((v >> (8 * i)) & 255));
        }
    }

    void add(uint32_t op, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
             uint32_t c, uint32_t style, const std::string &payload = "", uint32_t bottom = 0) {
        word(op);
        word(x);
        word(y);
        word(w);
        word(h);
        word(c);
        word(style);
        word(op == 8 ? 4u : static_cast<uint32_t>(payload.size()));
        if (op == 8) word(bottom);
        else bytes.insert(bytes.end(), payload.begin(), payload.end());
        count++;
    }

    void rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t c, uint32_t radius = 0) {
        add(1, x, y, w, h, c, radius);
    }

    void grad(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t top, uint32_t bottom, uint32_t radius = 0) {
        add(8, x, y, w, h, top, radius, "", bottom);
    }

    void text(uint32_t op, const std::string &s, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
              uint32_t c, uint32_t size, uint32_t weight = 400) {
        add(op, x, y, w, h, c, (size & 65535u) | (weight << 16), s);
    }

    void lang(const std::string &l) {
        add(4, 0, 0, 1, 1, 0, 0, l);
    }

    void img(const std::string &key, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
             uint32_t tint = 0, uint32_t style = 0) {
        add(3, x, y, w, h, tint, style, key);
    }

    void anim_photo(const std::string &key, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                    uint32_t tint_alpha, uint32_t zoom, uint32_t pan) {
        uint32_t style = 256u | ((zoom & 255u) << 16) | ((pan & 255u) << 24);
        add(5, x, y, w, h, tint_alpha, style, key);
    }

    void finish(uint32_t rev) {
        for (int i = 0; i < 4; i++) {
            bytes[8 + i] = static_cast<unsigned char>((count >> (8 * i)) & 255);
            bytes[12 + i] = static_cast<unsigned char>((rev >> (8 * i)) & 255);
        }
    }
};

static std::string read_file_str(const std::string &path) {
    FILE *f = std::fopen(path.c_str(), "rb");
    assert(f != nullptr);
    std::string out;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return out;
}

static void write_fra1(int dir_fd, const char *name, uint32_t w, uint32_t h, uint32_t seed, bool alpha_vary) {
    std::string tmp = std::string(".tmp-") + name;
    int fd = openat(dir_fd, tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
    assert(fd >= 0);
    std::vector<unsigned char> buf(12 + static_cast<size_t>(w) * h * 4);
    memcpy(buf.data(), "FRA1", 4);
    auto put32 = [&](size_t off, uint32_t v) {
        for (int i = 0; i < 4; i++) buf[off + i] = static_cast<unsigned char>((v >> (8 * i)) & 255);
    };
    put32(4, w);
    put32(8, h);
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint32_t r = (x * 7u + seed * 37u) & 255u;
            uint32_t g = (y * 11u + seed * 53u) & 255u;
            uint32_t b = ((x ^ y) * 5u + seed * 19u) & 255u;
            uint32_t a = alpha_vary ? (((x + y + seed) % 5u == 0) ? 0u : ((x * 3u + y) & 255u)) : 255u;
            uint32_t px = (a << 24) | (r << 16) | (g << 8) | b;
            put32(12 + (static_cast<size_t>(y) * w + x) * 4, px);
        }
    }
    size_t written = 0;
    while (written < buf.size()) {
        ssize_t n = write(fd, buf.data() + written, buf.size() - written);
        assert(n > 0);
        written += static_cast<size_t>(n);
    }
    close(fd);
    assert(renameat(dir_fd, tmp.c_str(), dir_fd, name) == 0);
}

static void write_corrupt_fra1(int dir_fd, const char *name) {
    std::string tmp = std::string(".tmp-") + name;
    int fd = openat(dir_fd, tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
    assert(fd >= 0);
    const char bad[] = "FRA1_CORRUPT_HEADER_BYTES";
    assert(write(fd, bad, sizeof(bad) - 1) == static_cast<ssize_t>(sizeof(bad) - 1));
    close(fd);
    assert(renameat(dir_fd, tmp.c_str(), dir_fd, name) == 0);
}

static int run_shell_tour(const char *assets_path, const char *state_path, const char *catalog_json_path) {
    std::string catalog_json = read_file_str(catalog_json_path);
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int state = open(state_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && state >= 0);

    {
        int pfd = openat(state, "alvidaa-prefs.json", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
        assert(pfd >= 0);
        const char prefs[] =
            "{\"alvidaa_idle_minutes\":1,"
            "\"alvidaa_favorites\":[\"netflix\",\"youtube\",\"prime\",\"disney\",\"42\"]}";
        assert(write(pfd, prefs, sizeof(prefs) - 1) == static_cast<ssize_t>(sizeof(prefs) - 1));
        close(pfd);
    }

    g_mon = Monitor{};
    g_mon.wrap_active = true;
    g_mon.verify_parity = true;

    {
        alvidaa::Hooks hooks;
        hooks.action = [](void *, alvidaa::Action, const std::string &, bool) { return false; };
        alvidaa::Shell ui(assets, state, hooks);
        uint64_t now = 1000;
        const int64_t wall = 1800000000000;
        ui.resume(now, wall);
        assert(ui.catalog(catalog_json));

        auto render = [&]() {
            assert(ui.render());
            assert(ui.pixels() != nullptr);
        };
        auto press = [&](alvidaa::Key k, uint64_t dt = 350) {
            now += 10;
            ui.key(k, true, now);
            ui.key(k, false, now + 1);
            now += dt;
            ui.tick(now, wall + static_cast<int64_t>(now));
        };

        // 1. Dock + artBefore fade animation frames
        render();
        now += 10;
        ui.key(alvidaa::Right, true, now);
        ui.key(alvidaa::Right, false, now + 1);
        for (int step = 0; step < 4; step++) {
            now += 80;
            ui.tick(now, wall + static_cast<int64_t>(now));
            render();
        }
        now += 100;
        ui.tick(now, wall + static_cast<int64_t>(now));
        render();
        // Page 2 of inputs (>6 inputs)
        for (int i = 0; i < 6; i++) press(alvidaa::Right);
        render();
        press(alvidaa::Left);
        render();
        press(alvidaa::Home);
        render();

        // 2. Shortcuts (brand-tint full-screen gradient + non-tinted tiles)
        press(alvidaa::Down);
        render();
        for (int i = 0; i < 7; i++) {
            press(alvidaa::Right);
            render();
        }
        for (int i = 0; i < 7; i++) press(alvidaa::Left);
        render();

        // 3. 28-app Apps grid (Left/Right/Down/Up focus-bar shift & scrolling)
        press(alvidaa::Select);
        render();
        press(alvidaa::Right);
        render();
        {
            struct fmtv_raster_stats st{};
            fmtv_raster_test_stats(g_mon.tracked, &st);
            assert(st.last_dirty_count <= 2);
            assert(st.last_dirty_area < (1920ULL * 1080ULL) * 5 / 100);
        }
        press(alvidaa::Down);
        render();
        {
            struct fmtv_raster_stats st{};
            fmtv_raster_test_stats(g_mon.tracked, &st);
            assert(st.last_dirty_count <= 2);
            assert(st.last_dirty_area < (1920ULL * 1080ULL) * 5 / 100);
        }
        // Scroll down to row 3 and back up
        press(alvidaa::Down);
        render();
        press(alvidaa::Down);
        render();
        press(alvidaa::Left);
        render();
        press(alvidaa::Up);
        render();
        press(alvidaa::Up);
        render();

        // Toast appear/disappear on locked/refused app launch
        press(alvidaa::Select);
        render();
        now += 2600;
        ui.tick(now, wall + static_cast<int64_t>(now));
        render();

        // 4. Settings & Keyboard
        press(alvidaa::Back);
        for (int i = 0; i < 7; i++) press(alvidaa::Right);
        press(alvidaa::Select); // Home settings
        render();
        press(alvidaa::Down);
        press(alvidaa::Select); // SettingsApps
        render();
        press(alvidaa::Select); // toggle hidden
        render();
        press(alvidaa::Right); // favorite full toast
        render();
        press(alvidaa::Back);
        press(alvidaa::Down);
        press(alvidaa::Select); // SettingsInputs
        render();
        press(alvidaa::Select); // Keyboard
        render();
        press(alvidaa::Right);
        press(alvidaa::Select);
        press(alvidaa::Down);
        press(alvidaa::Select);
        render();
        press(alvidaa::Back);

        // 5. Idle clock & wake
        press(alvidaa::Home);
        render();
        now += 60005;
        ui.tick(now, wall + static_cast<int64_t>(now));
        render();
        press(alvidaa::Down);
        render();

        assert(ui.suspend());
    }

    // 6. App groups in 28-app grid
    {
        int pfd = openat(state, "alvidaa-prefs.json", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
        assert(pfd >= 0);
        const char prefs[] =
            "{\"alvidaa_groups\":["
            "{\"name\":\"Streaming\",\"apps\":[\"netflix\",\"youtube\",\"prime\",\"disney\",\"42\",\"spotify\",\"max\",\"hulu\"]},"
            "{\"name\":\"Utilities\",\"apps\":[\"steam\",\"ted\",\"fox\",\"deezer\"]}]}";
        assert(write(pfd, prefs, sizeof(prefs) - 1) == static_cast<ssize_t>(sizeof(prefs) - 1));
        close(pfd);

        alvidaa::Shell ui(assets, state);
        uint64_t now = 2000;
        const int64_t wall = 1800000000000;
        ui.resume(now, wall);
        assert(ui.catalog(catalog_json));
        auto press = [&](alvidaa::Key k) {
            now += 10;
            ui.key(k, true, now);
            ui.key(k, false, now + 1);
            now += 350;
            ui.tick(now, wall + static_cast<int64_t>(now));
        };
        press(alvidaa::Down);
        press(alvidaa::Select);
        assert(ui.render());
        press(alvidaa::Right);
        assert(ui.render());
        press(alvidaa::Down);
        assert(ui.render());
        press(alvidaa::Down);
        assert(ui.render());
        assert(ui.suspend());
    }

    g_mon.wrap_active = false;
    close(assets);
    close(state);
    std::printf("shell_tour passed (%u parity-checked frames)\n", g_mon.frames);
    return 0;
}

static int run_synthetic_edge_cases(const char *assets_path, const char *images_path) {
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int images = open(images_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && images >= 0);

    write_fra1(images, "photo_kenburns.rgba", 640, 480, 11, true);

    struct fmtv_raster *r = __real_fmtv_raster_open_fd(assets);
    assert(r != nullptr);
    assert(__real_fmtv_raster_images(r, images) == 0);
    struct fmtv_raster *ref_r = nullptr;
#ifdef HAVE_REF_RASTER
    ref_r = ref_fmtv_raster_open_fd(assets);
    assert(ref_r != nullptr);
    assert(ref_fmtv_raster_images(ref_r, images) == 0);
#endif

    std::string active_lang;
    uint32_t rev = 1;
    auto step = [&](const FMTV2Builder &b, const std::string &next_lang, const char *label) {
        int rc = __real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size());
        if (rc != 0) {
            std::fprintf(stderr, "Cached draw failed (%d) at %s\n", rc, label);
            std::abort();
        }
        check_fresh_and_ref(r, b.bytes.data(), b.bytes.size(), assets, images, active_lang, ref_r, label);
        active_lang = next_lang;
    };

    // 1. Overlapping translucent + rounded rects (op==1 / op==8) & index-shift resync
    {
        FMTV2Builder b;
        b.grad(0, 0, 1920, 1080, 0xff112233u, 0xff221133u, 0);
        b.rect(100, 100, 400, 300, 0x80ff3344u, 36);
        b.grad(250, 180, 420, 320, 0x9022cc88u, 0x401144aau, 40);
        b.rect(320, 260, 200, 1, 0xccffffffu, 0);
        b.rect(800, 120, 120, 80, 0xb04488ffu, 90); // radius > w/2 and h/2 clamping (<= 100)
        b.finish(rev++);
        step(b, active_lang, "translucent-rects-1");

        // Insert a new op in the middle, shifting subsequent ops by +1
        b.reset();
        b.grad(0, 0, 1920, 1080, 0xff112233u, 0xff221133u, 0);
        b.rect(100, 100, 400, 300, 0x80ff3344u, 36);
        b.rect(1200, 600, 180, 120, 0xaaee8822u, 18); // inserted
        b.grad(250, 180, 420, 320, 0x9022cc88u, 0x401144aau, 40);
        b.rect(320, 260, 200, 1, 0xccffffffu, 0);
        b.rect(800, 120, 120, 80, 0xb04488ffu, 90);
        b.finish(rev++);
        step(b, active_lang, "translucent-rects-insert");

        // Revision-only identical frame -> last_dirty_count == 0
        b.finish(rev++);
        step(b, active_lang, "revision-only-noop");
        struct fmtv_raster_stats st{};
        fmtv_raster_test_stats(r, &st);
        assert(st.last_dirty_count == 0);
        assert(st.last_dirty_area == 0);
        assert(fmtv_raster_revision(r) == rev - 1);
    }

    // 2. op==4 language switch persisting across frames & affecting shaping
    {
        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff0d1117u, 0);
        b.lang("en");
        b.text(2, "fi fl ffi office waffle", 100, 100, 800, 80, 0xfff8fafcu, 42, 500);
        b.finish(rev++);
        step(b, "en", "lang-en-initial");

        // Persist "en" without op==4
        b.reset();
        b.rect(0, 0, 1920, 1080, 0xff0d1117u, 0);
        b.text(2, "fi fl ffi office waffle", 100, 100, 800, 80, 0xfff8fafcu, 42, 500);
        b.finish(rev++);
        step(b, "en", "lang-en-persist");

        // Switch to "tr" (Turkish disables fi ligature in many OpenType fonts)
        b.reset();
        b.rect(0, 0, 1920, 1080, 0xff0d1117u, 0);
        b.lang("tr");
        b.text(2, "fi fl ffi office waffle", 100, 100, 800, 80, 0xfff8fafcu, 42, 500);
        b.finish(rev++);
        step(b, "tr", "lang-tr-switch");

        // Persist "tr" without op==4
        b.reset();
        b.rect(0, 0, 1920, 1080, 0xff0d1117u, 0);
        b.text(2, "fi fl ffi office waffle", 100, 100, 800, 80, 0xfff8fafcu, 42, 500);
        b.finish(rev++);
        step(b, "tr", "lang-tr-persist");

        // Switch back to "en"
        b.reset();
        b.rect(0, 0, 1920, 1080, 0xff0d1117u, 0);
        b.lang("en");
        b.text(2, "fi fl ffi office waffle", 100, 100, 800, 80, 0xfff8fafcu, 42, 500);
        b.finish(rev++);
        step(b, "en", "lang-en-restore");
    }

    // 3. Missing glyphs inside & outside dirty rects
    {
        const std::string miss2 = "A\xF0\x90\x90\x80\xF0\x90\x90\x81Z";             // U+10400..U+10401 -> 2 missing
        const std::string miss3 = "B\xF0\x90\x90\x82\xF0\x90\x90\x83\xF0\x90\x90\x84Y"; // U+10402..U+10404 -> 3 missing
        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff101820u, 0);
        b.text(2, miss2, 80, 80, 400, 60, 0xffffffffu, 32, 500);
        b.text(2, miss3, 1200, 800, 400, 60, 0xffffffffu, 32, 500);
        b.rect(80, 400, 200, 100, 0xff224466u, 10);
        b.finish(rev++);
        step(b, active_lang, "missing-glyphs-1");
        assert(fmtv_raster_missing(r) == 5);

        // Mutate only middle rect; both missing-glyph text ops are outside dirty rect!
        b.reset();
        b.rect(0, 0, 1920, 1080, 0xff101820u, 0);
        b.text(2, miss2, 80, 80, 400, 60, 0xffffffffu, 32, 500);
        b.text(2, miss3, 1200, 800, 400, 60, 0xffffffffu, 32, 500);
        b.rect(80, 400, 200, 100, 0xffcc4422u, 10);
        b.finish(rev++);
        step(b, active_lang, "missing-glyphs-outside-dirty");
        assert(fmtv_raster_missing(r) == 5);

        // Mutate top-left text to 4 missing glyphs while bottom-right remains outside dirty rect
        const std::string miss4 = miss2 + "\xF0\x90\x90\x85\xF0\x90\x90\x86";
        b.reset();
        b.rect(0, 0, 1920, 1080, 0xff101820u, 0);
        b.text(2, miss4, 80, 80, 400, 60, 0xffffffffu, 32, 500);
        b.text(2, miss3, 1200, 800, 400, 60, 0xffffffffu, 32, 500);
        b.rect(80, 400, 200, 100, 0xffcc4422u, 10);
        b.finish(rev++);
        step(b, active_lang, "missing-glyphs-mixed-dirty");
        assert(fmtv_raster_missing(r) == 7);
    }

    // 4. op==2/6/7 alignment (left/center/right), multi-line, empty, and >256 B uncached shape path
    {
        std::string long_str;
        for (int i = 0; i < 20; i++) long_str += "Alvidaa-0123456789 ";
        long_str += "\xF0\x90\x90\x90"; // > 360 bytes with a missing glyph at end
        assert(long_str.size() > 256);

        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff090d12u, 0);
        b.text(2, "Multi\nLine\nText", 100, 80, 500, 220, 0xfff8fafcu, 36, 300);
        b.text(6, "Centered Title", 400, 100, 600, 60, 0xff60a5fau, 32, 700);
        b.text(7, "Right Label", 1000, 100, 600, 60, 0xff34d399u, 32, 600);
        b.text(2, "", 100, 320, 200, 40, 0xffffffffu, 24, 400);
        b.text(6, long_str, 100, 400, 1720, 60, 0xffe2e8f0u, 24, 500);
        b.text(7, long_str, 100, 500, 1720, 60, 0xfffbbf24u, 22, 400);
        b.finish(rev++);
        step(b, active_lang, "text-align-multiline-long");

        // Touch two disjoint rects intersecting the long_str (>256B) so pre_glyphs is used twice
        b.rect(120, 410, 80, 40, 0x80ff0000u, 4);
        b.rect(1400, 410, 80, 40, 0x8000ff00u, 4);
        b.finish(rev++);
        step(b, active_lang, "text-long-multi-dirty-rect");
    }

    // 5. op==3 cover/contain/radius/tint & op==5 animated photo_* zoom/pan/tint
    {
        FMTV2Builder b;
        b.img("wallpaper", 0, 0, 1920, 1080, 0, 0);
        b.img("icon_netflix", 100, 100, 180, 120, 0, 0);              // contain, no radius, no tint
        b.img("icon_youtube", 320, 100, 180, 120, 0, 24);             // contain, radius 24
        b.img("symbol_apps", 540, 100, 180, 120, 0x80ff4488u, 256);   // cover, translucent tint
        b.img("art_gamepad-2", 760, 100, 220, 140, 0xffffffffu, 256 | 28); // cover, radius 28, white tint
        b.anim_photo("photo_kenburns", 100, 300, 640, 360, 255, 20, 10);
        b.anim_photo("photo_kenburns", 800, 300, 640, 360, 140, 60, 85);
        b.finish(rev++);
        step(b, active_lang, "images-op3-op5-frame1");

        b.reset();
        b.img("wallpaper", 0, 0, 1920, 1080, 0, 0);
        b.img("icon_netflix", 100, 100, 180, 120, 0, 0);
        b.img("icon_youtube", 320, 100, 180, 120, 0, 24);
        b.img("symbol_apps", 540, 100, 180, 120, 0x80ff4488u, 256);
        b.img("art_gamepad-2", 760, 100, 220, 140, 0xffffffffu, 256 | 28);
        b.anim_photo("photo_kenburns", 100, 300, 640, 360, 200, 45, 50);
        b.anim_photo("photo_kenburns", 800, 300, 640, 360, 255, 75, 95);
        b.finish(rev++);
        step(b, active_lang, "images-op3-op5-frame2");
    }

#ifdef HAVE_REF_RASTER
    ref_fmtv_raster_close(ref_r);
#endif
    __real_fmtv_raster_close(r);
    close(assets);
    close(images);
    std::printf("synthetic_edge_cases passed\n");
    return 0;
}

static int run_invalidation_tests(const char *assets_path, const char *dir1_path, const char *dir2_path) {
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int dir1 = open(dir1_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int dir2 = open(dir2_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && dir1 >= 0 && dir2 >= 0);

    write_fra1(dir1, "photo_bg.rgba", 320, 240, 1, false);
    write_fra1(dir1, "photo_swap.rgba", 200, 150, 2, false);
    write_fra1(dir2, "photo_swap.rgba", 200, 150, 99, false);

    struct fmtv_raster *r = __real_fmtv_raster_open_fd(assets);
    assert(r != nullptr);
    assert(__real_fmtv_raster_images(r, dir1) == 0);
    struct fmtv_raster *ref_r = nullptr;
#ifdef HAVE_REF_RASTER
    ref_r = ref_fmtv_raster_open_fd(assets);
    assert(ref_r != nullptr);
    assert(ref_fmtv_raster_images(ref_r, dir1) == 0);
#endif

    uint32_t rev = 1;
    FMTV2Builder b;
    b.rect(0, 0, 1920, 1080, 0xff101827u, 0);
    b.img("photo_bg", 100, 100, 320, 240, 0, 0);
    b.img("photo_swap", 500, 100, 200, 150, 0, 0);
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    check_fresh_and_ref(r, b.bytes.data(), b.bytes.size(), assets, dir1, "", ref_r, "inv-initial");

    std::vector<uint32_t> frame1_px(fmtv_raster_pixels(r), fmtv_raster_pixels(r) + 1920u * 1080u);

    // 1. Atomic rename of photo_bg.rgba with identical FMTV2 bytes (except revision)
    write_fra1(dir1, "photo_bg.rgba", 400, 300, 42, true);
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    check_fresh_and_ref(r, b.bytes.data(), b.bytes.size(), assets, dir1, "", ref_r, "inv-atomic-rename");
    assert(memcmp(frame1_px.data(), fmtv_raster_pixels(r), FRAME_BYTES) != 0);

    // 2. Deletion of photo_bg.rgba -> returns 0 and reverts cleanly
    assert(unlinkat(dir1, "photo_bg.rgba", 0) == 0);
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    check_fresh_and_ref(r, b.bytes.data(), b.bytes.size(), assets, dir1, "", ref_r, "inv-deleted");
    // Verify photo_bg region reverted cleanly to background 0xff101827
    assert(fmtv_raster_pixels(r)[150 * 1920 + 150] == 0xff101827u);

    // 3. Corrupt FRA1 -> returns -1 and resets has_prev so subsequent valid draw recovers
    write_fra1(dir1, "photo_bg.rgba", 320, 240, 7, false);
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    check_fresh_and_ref(r, b.bytes.data(), b.bytes.size(), assets, dir1, "", ref_r, "inv-before-corrupt");

    write_corrupt_fra1(dir1, "photo_bg.rgba");
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == -1);
#ifdef HAVE_REF_RASTER
    assert(ref_fmtv_raster_draw(ref_r, b.bytes.data(), b.bytes.size()) == -1);
#endif

    // Restore valid photo_bg -> must NOT skip redraw due to stale prev_cmds
    write_fra1(dir1, "photo_bg.rgba", 320, 240, 77, false);
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    check_fresh_and_ref(r, b.bytes.data(), b.bytes.size(), assets, dir1, "", ref_r, "inv-after-corrupt");
    {
        struct fmtv_raster_stats st{};
        fmtv_raster_test_stats(r, &st);
        assert(st.last_dirty_count == 1 && st.last_dirty_area == 1920ULL * 1080ULL);
    }

    // 4. fmtv_raster_images() directory fd swap -> immediately serves dir2's photo_swap
    std::vector<uint32_t> before_swap(fmtv_raster_pixels(r), fmtv_raster_pixels(r) + 1920u * 1080u);
    assert(__real_fmtv_raster_images(r, dir2) == 0);
#ifdef HAVE_REF_RASTER
    assert(ref_fmtv_raster_images(ref_r, dir2) == 0);
#endif
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    check_fresh_and_ref(r, b.bytes.data(), b.bytes.size(), assets, dir2, "", ref_r, "inv-dir-swap");
    assert(memcmp(before_swap.data(), fmtv_raster_pixels(r), FRAME_BYTES) != 0);

#ifdef HAVE_REF_RASTER
    ref_fmtv_raster_close(ref_r);
#endif
    __real_fmtv_raster_close(r);
    close(assets);
    close(dir1);
    close(dir2);
    std::printf("invalidation_tests passed\n");
    return 0;
}

static int run_whitebox_caps(const char *assets_path, const char *images_path) {
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int images = open(images_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && images >= 0);

    // Create 72 distinct small raw photos (64x64 = 16,384 B each -> 1.18 MiB << 16 MiB)
    for (int i = 0; i < 72; i++) {
        char name[64];
        std::snprintf(name, sizeof name, "photo_small_%02d.rgba", i);
        write_fra1(images, name, 64, 64, static_cast<uint32_t>(i + 101), false);
    }

    // Create 70 distinct raw photos (400x300 = 480,000 B each -> 33.6 MiB > 16 MiB)
    for (int i = 0; i < 70; i++) {
        char name[64];
        std::snprintf(name, sizeof name, "photo_cap_%02d.rgba", i);
        write_fra1(images, name, 400, 300, static_cast<uint32_t>(i + 1), false);
    }

    struct fmtv_raster *r = __real_fmtv_raster_open_fd(assets);
    assert(r != nullptr);
    assert(__real_fmtv_raster_images(r, images) == 0);
    struct fmtv_raster *ref_r = nullptr;
#ifdef HAVE_REF_RASTER
    ref_r = ref_fmtv_raster_open_fd(assets);
    assert(ref_r != nullptr);
    assert(ref_fmtv_raster_images(ref_r, images) == 0);
#endif
    uint32_t rev = 1;

    auto assert_caps = [&]() {
        struct fmtv_raster_stats st{};
        fmtv_raster_test_stats(r, &st);
        assert(st.raw_bytes <= 16u * 1024u * 1024u);
        assert(st.raw_entries <= 64u);
        assert(st.scaled_bytes <= 8u * 1024u * 1024u);
        assert(st.scaled_entries <= 128u);
        assert(st.glyph_bytes <= 4u * 1024u * 1024u);
        assert(st.glyph_entries <= 2048u);
        assert(st.shape_bytes <= 2u * 1024u * 1024u);
        assert(st.shape_entries <= 512u);
    };

    // Exercise MAX_RAW_ENTRIES (72 distinct 64x64 photos -> capped at 64 entries)
    for (int batch = 0; batch < 6; batch++) {
        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff000000u, 0);
        for (int k = 0; k < 12; k++) {
            char key[64];
            std::snprintf(key, sizeof key, "photo_small_%02d", batch * 12 + k);
            b.img(key, static_cast<uint32_t>(k * 100), 100, 64, 64, 0, 0);
        }
        b.finish(rev++);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        assert_caps();
    }
    {
        struct fmtv_raster_stats st{};
        fmtv_raster_test_stats(r, &st);
        assert(st.raw_entries == 64u);
        assert(st.raw_bytes <= 16u * 1024u * 1024u);
    }

    // Exercise MAX_RAW_BYTES (70 distinct 400x300 photos -> capped by 16 MiB byte limit)
    for (int batch = 0; batch < 7; batch++) {
        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff000000u, 0);
        for (int k = 0; k < 10; k++) {
            char key[64];
            std::snprintf(key, sizeof key, "photo_cap_%02d", batch * 10 + k);
            b.img(key, static_cast<uint32_t>(k * 160), 100, 150, 120, 0, 0);
        }
        b.finish(rev++);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        assert_caps();
    }
    {
        struct fmtv_raster_stats st{};
        fmtv_raster_test_stats(r, &st);
        assert(st.raw_entries > 0 && st.raw_entries < 64u);
        assert(st.raw_bytes <= 16u * 1024u * 1024u);
    }

    // Exercise MAX_SCALED_BYTES (8 distinct ~1000x500 scaled sizes = ~2 MiB each -> ~16 MiB > 8 MiB)
    for (int k = 0; k < 8; k++) {
        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff000000u, 0);
        uint32_t w = static_cast<uint32_t>(1000 + k * 2);
        uint32_t h = static_cast<uint32_t>(500 + k);
        b.img("icon_netflix", 0, 0, w, h, 0, 256);
        b.finish(rev++);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        assert_caps();
    }
    {
        struct fmtv_raster_stats st{};
        fmtv_raster_test_stats(r, &st);
        assert(st.scaled_entries > 0 && st.scaled_entries < 128u);
        assert(st.scaled_bytes <= 8u * 1024u * 1024u);
    }

    // Exercise MAX_SCALED_SINGLE bypass (1400x800 = 4,480,000 B > 4 MiB)
    {
        struct fmtv_raster_stats before_big{};
        fmtv_raster_test_stats(r, &before_big);

        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff000000u, 0);
        b.img("icon_netflix", 0, 0, 1400, 800, 0, 256);
        b.finish(rev++);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        check_fresh_and_ref(r, b.bytes.data(), b.bytes.size(), assets, images, "", ref_r, "caps-scaled-single-bypass");

        struct fmtv_raster_stats after_big{};
        fmtv_raster_test_stats(r, &after_big);
        assert(after_big.scaled_entries == before_big.scaled_entries);
        assert(after_big.scaled_bytes == before_big.scaled_bytes);
    }

    // Feed >128 distinct scaled variants
    for (int batch = 0; batch < 7; batch++) {
        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff000000u, 0);
        for (int k = 0; k < 20; k++) {
            int idx = batch * 20 + k;
            uint32_t w = static_cast<uint32_t>(40 + (idx % 35));
            uint32_t h = static_cast<uint32_t>(40 + (idx / 35) * 10);
            b.img("icon_netflix", static_cast<uint32_t>((k % 10) * 180), static_cast<uint32_t>((k / 10) * 180),
                  w, h, 0, static_cast<uint32_t>((idx & 1) ? 256 : 0));
        }
        b.finish(rev++);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        assert_caps();
    }

    // Feed >2048 distinct glyph keys (25 sizes * 90 ASCII printable chars = 2250 keys)
    std::string ascii_chars;
    for (int ch = 33; ch <= 122; ch++) ascii_chars.push_back(static_cast<char>(ch));
    for (int s = 0; s < 25; s++) {
        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff000000u, 0);
        b.text(2, ascii_chars, 40, 100, 1800, 80, 0xffffffffu, static_cast<uint32_t>(14 + s), 500);
        b.finish(rev++);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        assert_caps();
    }

    // Feed >512 distinct short strings
    for (int batch = 0; batch < 22; batch++) {
        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff000000u, 0);
        for (int k = 0; k < 25; k++) {
            char txt[64];
            std::snprintf(txt, sizeof txt, "shape_cap_item_%04d", batch * 25 + k);
            b.text(2, txt, 40, static_cast<uint32_t>(k * 36), 600, 32, 0xffffffffu, 20, 400);
        }
        b.finish(rev++);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        assert_caps();
    }

    struct fmtv_raster_stats final_st{};
    fmtv_raster_test_stats(r, &final_st);
    assert(final_st.raw_entries > 0 && final_st.raw_entries <= 64u && final_st.raw_bytes <= 16u * 1024u * 1024u);
    assert(final_st.scaled_entries == 128u);
    assert(final_st.glyph_entries == 2048u);
    assert(final_st.shape_entries == 512u);

#ifdef HAVE_REF_RASTER
    ref_fmtv_raster_close(ref_r);
#endif
    __real_fmtv_raster_close(r);
    close(assets);
    close(images);
    std::printf("whitebox_caps passed\n");
    return 0;
}

static int run_teardown_stress(const char *assets_path, const char *dir1_path, const char *dir2_path,
                               const char *state_path, const char *catalog_json_path) {
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int dir1 = open(dir1_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int dir2 = open(dir2_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int state = open(state_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && dir1 >= 0 && dir2 >= 0 && state >= 0);

    write_fra1(dir1, "photo_stress.rgba", 300, 200, 5, true);
    write_fra1(dir2, "photo_stress.rgba", 300, 200, 9, false);

    std::string long_str(300, 'X');
    for (int cycle = 0; cycle < 5; cycle++) {
        struct fmtv_raster *r = __real_fmtv_raster_open_fd(assets);
        assert(r != nullptr);
        assert(__real_fmtv_raster_images(r, dir1) == 0);

        FMTV2Builder b;
        b.img("wallpaper", 0, 0, 1920, 1080, 0, 0);
        b.img("icon_netflix", 100, 100, 128, 128, 0x80ff00ffu, 20);
        b.anim_photo("photo_stress", 300, 100, 400, 300, 200, 25, 40);
        b.lang("en");
        b.text(2, "Short text", 100, 500, 400, 60, 0xffffffffu, 28, 600);
        b.text(6, long_str, 100, 600, 1600, 60, 0xff94a3b8u, 22, 400);
        b.finish(1);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);

        assert(__real_fmtv_raster_images(r, dir2) == 0);
        b.finish(2);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);

        __real_fmtv_raster_close(r);
    }

    // Shell suspend/resume lifecycle under ASan/UBSan
    {
        std::string catalog_json = read_file_str(catalog_json_path);
        alvidaa::Shell ui(assets, state);
        uint64_t now = 1000;
        const int64_t wall = 1800000000000;
        for (int c = 0; c < 3; c++) {
            ui.resume(now, wall);
            if (c == 0) assert(ui.catalog(catalog_json));
            assert(ui.render());
            now += 20;
            ui.key(alvidaa::Down, true, now);
            ui.key(alvidaa::Down, false, now + 1);
            now += 350;
            ui.tick(now, wall + static_cast<int64_t>(now));
            assert(ui.render());
            assert(ui.suspend());
        }
    }

    close(assets);
    close(dir1);
    close(dir2);
    close(state);
    std::printf("teardown_stress passed\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    std::string mode = argv[1];
    if (mode == "shell_tour" && argc == 5) return run_shell_tour(argv[2], argv[3], argv[4]);
    if (mode == "synthetic" && argc == 4) return run_synthetic_edge_cases(argv[2], argv[3]);
    if (mode == "invalidation" && argc == 5) return run_invalidation_tests(argv[2], argv[3], argv[4]);
    if (mode == "caps" && argc == 4) return run_whitebox_caps(argv[2], argv[3]);
    if (mode == "teardown" && argc == 7) return run_teardown_stress(argv[2], argv[3], argv[4], argv[5], argv[6]);
    return 2;
}
'''

BENCH_CPP = r'''
#include "alvidaa/shell.hpp"
#include <cassert>
#include <cstdio>
#include <fcntl.h>
#include <string>
#include <unistd.h>

static std::string read_file_str(const std::string &path) {
    FILE *f = std::fopen(path.c_str(), "rb");
    assert(f != nullptr);
    std::string out;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return out;
}

int main(int argc, char **argv) {
    if (argc != 4) return 2;
    std::string catalog_json = read_file_str(argv[3]);
    int assets = open(argv[1], O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int state = open(argv[2], O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && state >= 0);

    {
        int pfd = openat(state, "alvidaa-prefs.json", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
        assert(pfd >= 0);
        const char prefs[] = "{\"alvidaa_favorites\":[\"netflix\",\"youtube\",\"prime\",\"disney\",\"42\"]}";
        assert(write(pfd, prefs, sizeof(prefs) - 1) == static_cast<ssize_t>(sizeof(prefs) - 1));
        close(pfd);
    }

    alvidaa::Shell ui(assets, state);
    uint64_t now = 1000;
    const int64_t wall = 1800000000000;
    ui.resume(now, wall);
    assert(ui.catalog(catalog_json));

    auto press = [&](alvidaa::Key k, uint64_t dt = 350) {
        now += 10;
        ui.key(k, true, now);
        ui.key(k, false, now + 1);
        now += dt;
        ui.tick(now, wall + static_cast<int64_t>(now));
    };

    // 1. Dock cold + warm nav avg
    assert(ui.render());
    double dock_cold_ms = static_cast<double>(ui.lastRenderMicros()) / 1000.0;

    // Warm up caches on Dock
    press(alvidaa::Right);
    assert(ui.render());
    double dock_warm_total = 0.0;
    const int dock_iters = 20;
    for (int i = 0; i < dock_iters; i++) {
        press((i % 2 == 0) ? alvidaa::Right : alvidaa::Left);
        assert(ui.render());
        dock_warm_total += static_cast<double>(ui.lastRenderMicros()) / 1000.0;
    }
    double dock_warm_ms = dock_warm_total / dock_iters;

    // 2. Shortcuts cold + warm nav avg
    assert(ui.suspend());
    ui.resume(now, wall);
    press(alvidaa::Down);
    assert(ui.render());
    double shortcuts_cold_ms = static_cast<double>(ui.lastRenderMicros()) / 1000.0;

    press(alvidaa::Right);
    assert(ui.render());
    double shortcuts_warm_total = 0.0;
    const int sc_iters = 20;
    for (int i = 0; i < sc_iters; i++) {
        press((i % 6 < 3) ? alvidaa::Right : alvidaa::Left);
        assert(ui.render());
        shortcuts_warm_total += static_cast<double>(ui.lastRenderMicros()) / 1000.0;
    }
    double shortcuts_warm_ms = shortcuts_warm_total / sc_iters;

    // 3. 28-app Apps grid cold + warm nav avg + full-screen scroll
    assert(ui.suspend());
    ui.resume(now, wall);
    press(alvidaa::Down);
    press(alvidaa::Select);
    assert(ui.render());
    double apps_cold_ms = static_cast<double>(ui.lastRenderMicros()) / 1000.0;

    press(alvidaa::Right);
    assert(ui.render());
    double apps_warm_total = 0.0;
    const int apps_iters = 20;
    for (int i = 0; i < apps_iters; i++) {
        press((i % 2 == 0) ? alvidaa::Right : alvidaa::Left);
        assert(ui.render());
        apps_warm_total += static_cast<double>(ui.lastRenderMicros()) / 1000.0;
    }
    double apps_warm_ms = apps_warm_total / apps_iters;

    // Full-screen scroll: row 0 -> row 2 -> row 3 (scrolls) and back up
    press(alvidaa::Down);
    assert(ui.render());
    press(alvidaa::Down);
    assert(ui.render());
    double scroll_total = 0.0;
    const int scroll_iters = 10;
    for (int i = 0; i < scroll_iters; i++) {
        press((i % 2 == 0) ? alvidaa::Down : alvidaa::Up);
        assert(ui.render());
        scroll_total += static_cast<double>(ui.lastRenderMicros()) / 1000.0;
    }
    double apps_scroll_ms = scroll_total / scroll_iters;

    assert(ui.suspend());
    close(assets);
    close(state);

    std::printf("{\"dock_cold_ms\":%.3f,\"dock_warm_ms\":%.3f,"
                "\"shortcuts_cold_ms\":%.3f,\"shortcuts_warm_ms\":%.3f,"
                "\"apps_cold_ms\":%.3f,\"apps_warm_ms\":%.3f,\"apps_scroll_ms\":%.3f}\n",
                dock_cold_ms, dock_warm_ms,
                shortcuts_cold_ms, shortcuts_warm_ms,
                apps_cold_ms, apps_warm_ms, apps_scroll_ms);
    return 0;
}
'''


def pkg_config_flags():
    cflags = shlex.split(subprocess.check_output(
        ['pkg-config', '--cflags', 'freetype2', 'harfbuzz'], text=True))
    libs = shlex.split(subprocess.check_output(
        ['pkg-config', '--libs', 'freetype2', 'harfbuzz'], text=True))
    return cflags, libs


def write_fra1_file(path: Path, width: int, height: int, seed: int):
    buf = bytearray(12 + width * height * 4)
    buf[0:4] = b'FRA1'
    struct.pack_into('<II', buf, 4, width, height)
    off = 12
    for y in range(height):
        for x in range(width):
            r = (x * 5 + seed * 41) & 0xff
            g = (y * 9 + seed * 67) & 0xff
            b = ((x + y) * 3 + seed * 29) & 0xff
            a = 0 if (x < 8 or y < 8 or x >= width - 8 or y >= height - 8) else 255
            struct.pack_into('<I', buf, off, (a << 24) | (r << 16) | (g << 8) | b)
            off += 4
    path.write_bytes(buf)
    path.chmod(0o600)


def generate_test_assets_and_catalog(root: Path):
    assets_dir = root / 'assets'
    subprocess.run(
        ['node', '-e',
         f'require({json.dumps(str(HERE / "alvidaa/assets.cjs"))}).prepareAssets({json.dumps(str(assets_dir))});'],
        check=True, timeout=120, capture_output=True, text=True,
    )
    # Add 9 custom FRA1 icons for a rich 28-app catalog (13 built-in + 9 custom + 6 brand-initial)
    for i in range(9):
        write_fra1_file(assets_dir / f'icon_extra_{i}.rgba', 256, 256, i + 10)

    builtin_icons = [
        ('netflix', 'Netflix', 'icon_netflix'),
        ('youtube', 'YouTube', 'icon_youtube'),
        ('prime', 'Prime Video', 'icon_prime'),
        ('spotify', 'Spotify', 'icon_spotify'),
        ('max', 'Max', 'icon_max'),
        ('steam', 'Steam Link', 'icon_steam'),
        ('deezer', 'Deezer', 'icon_deezer'),
        ('fox', 'Fox Sports', 'icon_fox'),
        ('googleplay', 'Google Play', 'icon_googleplay'),
        ('jellyfin', 'Jellyfin', 'icon_jellyfin'),
        ('redbull', 'Red Bull TV', 'icon_redbull'),
        ('ted', 'TED', 'icon_ted'),
        ('youtubekids', 'YouTube Kids', 'icon_youtubekids'),
    ]
    apps = []
    for app_id, name, icon_key in builtin_icons:
        apps.append({'id': app_id, 'name': name, 'iconKey': icon_key, 'launchable': True})
    for i in range(9):
        apps.append({'id': f'extra_{i}', 'name': f'Channel {i + 1}', 'iconKey': f'icon_extra_{i}', 'launchable': True})
    brand_apps = [
        ('disney', 'Disney+'),
        ('42', 'Plex'),
        ('hulu', 'Hulu'),
        ('appletv', 'Apple TV'),
        ('browser', 'Browser'),
        ('livetv', 'Live TV'),
    ]
    for app_id, name in brand_apps:
        apps.append({'id': app_id, 'name': name, 'launchable': app_id in ('42', 'browser')})
    assert len(apps) == 28

    inputs = [
        {'id': 'hdmi1', 'name': 'HDMI 1', 'deviceName': 'PlayStation 5', 'connected': True, 'iconKey': 'art_gamepad-2'},
        {'id': 'hdmi2', 'name': 'HDMI 2', 'deviceName': 'Apple TV 4K', 'connected': True, 'iconKey': 'art_cast'},
        {'id': 'hdmi3', 'name': 'HDMI 3', 'deviceName': 'Workstation PC', 'connected': False, 'iconKey': 'art_cpu'},
        {'id': 'hdmi4', 'name': 'HDMI 4', 'deviceName': 'Blu-ray Player', 'connected': False, 'iconKey': 'art_disc'},
        {'id': 'usb1', 'name': 'USB 1', 'deviceName': 'Media Stick', 'connected': True, 'iconKey': 'art_usb'},
        {'id': 'mon1', 'name': 'DisplayPort', 'deviceName': 'Studio Monitor', 'connected': False, 'iconKey': 'art_monitor'},
        {'id': 'tv1', 'name': 'Antenna TV', 'deviceName': 'Broadcast Tuner', 'connected': True, 'iconKey': 'art_tv'},
        {'id': 'aux1', 'name': 'AV Input', 'deviceName': 'Composite Box', 'connected': False},
    ]
    catalog = {'apps': apps, 'inputs': inputs}
    catalog_path = root / 'catalog.json'
    catalog_path.write_text(json.dumps(catalog), encoding='utf-8')
    return assets_dir, catalog_path


def extract_ref_raster(build_dir: Path, ref_commit: str):
    out = subprocess.check_output(
        ['git', '-C', str(REPO_ROOT), 'show', f'{ref_commit}:backends/directfb-launcher/fmtv/raster.c'],
        timeout=30,
    )
    (build_dir / 'ref_raster.c').write_bytes(out)
    shutil.copy2(HERE / 'fmtv/raster.h', build_dir / 'raster.h')
    ref_wrapper = build_dir / 'ref_wrapper.c'
    ref_wrapper.write_text(REF_WRAPPER_C, encoding='utf-8')
    return ref_wrapper


def compile_test_binary(build_dir: Path, ref_commit: str = None, extra_flags=None, with_wrap=True):
    cflags, libs = pkg_config_flags()
    extra = list(extra_flags or [])
    includes = ['-I' + str(HERE / 'emulator/include'), '-I' + str(HERE)]
    objs = []

    raster_obj = build_dir / 'raster.o'
    subprocess.run(
        ['cc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-O2', '-Wall', '-Wextra', '-Werror',
         '-DFMTV_RASTER_TEST', *extra, '-I' + str(HERE / 'fmtv'), *cflags,
         '-c', str(HERE / 'fmtv/raster.c'), '-o', str(raster_obj)],
        check=True, timeout=60,
    )
    objs.append(str(raster_obj))

    shell_obj = build_dir / 'shell.o'
    subprocess.run(
        ['c++', '-std=c++11', '-D_POSIX_C_SOURCE=200809L', '-O2', '-Wall', '-Wextra', '-Werror',
         *extra, *includes, *cflags, '-c', str(HERE / 'alvidaa/shell.cpp'), '-o', str(shell_obj)],
        check=True, timeout=60,
    )
    objs.append(str(shell_obj))

    defines = []
    if ref_commit:
        ref_wrapper = extract_ref_raster(build_dir, ref_commit)
        ref_obj = build_dir / 'ref_raster.o'
        subprocess.run(
            ['cc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-O2', '-Wall', '-Wextra', '-Werror',
             *extra, '-I' + str(build_dir), *cflags, '-c', str(ref_wrapper), '-o', str(ref_obj)],
            check=True, timeout=60,
        )
        objs.append(str(ref_obj))
        defines.append('-DHAVE_REF_RASTER')

    harness_cpp = build_dir / 'harness.cpp'
    harness_cpp.write_text(TEST_HARNESS_CPP, encoding='utf-8')
    binary = build_dir / 'fmtv-raster-tests'
    link_wrap = [
        '-Wl,--wrap=fmtv_raster_open_fd,--wrap=fmtv_raster_images,--wrap=fmtv_raster_close,--wrap=fmtv_raster_draw'
    ] if with_wrap else []
    subprocess.run(
        ['c++', '-std=c++11', '-D_POSIX_C_SOURCE=200809L', '-O2', '-Wall', '-Wextra', '-Werror',
         *extra, *defines, *includes, str(harness_cpp), *objs, *link_wrap, *libs, '-lm', '-o', str(binary)],
        check=True, timeout=60,
    )
    return binary


class FmtvRasterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix='fmtv-raster-suite-')
        cls.root = Path(cls.tmp.name)
        cls.build_dir = cls.root / 'build'
        cls.build_dir.mkdir(mode=0o700)
        cls.assets_dir, cls.catalog_path = generate_test_assets_and_catalog(cls.root)
        cls.ref_commit = os.environ.get('FMTV_RASTER_REF_COMMIT', '').strip() or None
        cls.binary = compile_test_binary(cls.build_dir, ref_commit=cls.ref_commit)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def _run_case(self, *args):
        res = subprocess.run([str(self.binary), *args], capture_output=True, text=True, timeout=180)
        self.assertEqual(res.returncode, 0, f'stdout:\n{res.stdout}\nstderr:\n{res.stderr}')
        return res.stdout

    def test_real_shell_tour_parity(self):
        state = self.root / 'state-shell'
        state.mkdir(mode=0o700, exist_ok=True)
        out = self._run_case('shell_tour', str(self.assets_dir), str(state), str(self.catalog_path))
        self.assertIn('shell_tour passed', out)

    def test_synthetic_edge_cases_parity(self):
        img_dir = self.root / 'images-synth'
        img_dir.mkdir(mode=0o700, exist_ok=True)
        out = self._run_case('synthetic', str(self.assets_dir), str(img_dir))
        self.assertIn('synthetic_edge_cases passed', out)

    def test_photo_invalidation_and_dir_swap(self):
        dir1 = self.root / 'images-inv1'
        dir2 = self.root / 'images-inv2'
        dir1.mkdir(mode=0o700, exist_ok=True)
        dir2.mkdir(mode=0o700, exist_ok=True)
        out = self._run_case('invalidation', str(self.assets_dir), str(dir1), str(dir2))
        self.assertIn('invalidation_tests passed', out)

    def test_whitebox_cache_caps(self):
        img_dir = self.root / 'images-caps'
        img_dir.mkdir(mode=0o700, exist_ok=True)
        out = self._run_case('caps', str(self.assets_dir), str(img_dir))
        self.assertIn('whitebox_caps passed', out)

    def test_teardown_lifecycle_asan_ubsan(self):
        asan_dir = self.root / 'build-asan'
        asan_dir.mkdir(mode=0o700, exist_ok=True)
        probe = asan_dir / 'probe.c'
        probe.write_text('#include <stdlib.h>\nint main(void){void *p=malloc(8);free(p);return 0;}\n', encoding='utf-8')
        try:
            subprocess.run(['cc', '-fsanitize=address,undefined', str(probe), '-o', str(asan_dir / 'probe')],
                           check=True, capture_output=True, timeout=30)
            probe_run = subprocess.run([str(asan_dir / 'probe')], capture_output=True, timeout=15)
            if probe_run.returncode != 0:
                self.skipTest('ASan/UBSan runtime not supported on this host')
        except subprocess.CalledProcessError:
            self.skipTest('Compiler rejected -fsanitize=address,undefined')

        asan_bin = compile_test_binary(asan_dir, ref_commit=None,
                                       extra_flags=['-fsanitize=address,undefined', '-fno-omit-frame-pointer'])
        dir1 = self.root / 'images-asan1'
        dir2 = self.root / 'images-asan2'
        state_asan = self.root / 'state-asan'
        dir1.mkdir(mode=0o700, exist_ok=True)
        dir2.mkdir(mode=0o700, exist_ok=True)
        state_asan.mkdir(mode=0o700, exist_ok=True)
        res = subprocess.run(
            [str(asan_bin), 'teardown', str(self.assets_dir), str(dir1), str(dir2),
             str(state_asan), str(self.catalog_path)],
            capture_output=True, text=True, timeout=120,
        )
        self.assertEqual(res.returncode, 0, f'stdout:\n{res.stdout}\nstderr:\n{res.stderr}')
        self.assertIn('teardown_stress passed', res.stdout)


def compile_bench_binary(build_dir: Path, name: str, raster_c: Path, header_dir: Path):
    cflags, libs = pkg_config_flags()
    includes = ['-I' + str(HERE / 'emulator/include'), '-I' + str(HERE)]
    raster_obj = build_dir / f'{name}_raster.o'
    shell_obj = build_dir / f'{name}_shell.o'
    bench_cpp = build_dir / f'{name}_bench.cpp'
    bench_cpp.write_text(BENCH_CPP, encoding='utf-8')

    subprocess.run(
        ['cc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-O2', '-Wall', '-Wextra', '-Werror',
         '-I' + str(header_dir), *cflags, '-c', str(raster_c), '-o', str(raster_obj)],
        check=True, timeout=60,
    )
    subprocess.run(
        ['c++', '-std=c++11', '-D_POSIX_C_SOURCE=200809L', '-O2', '-Wall', '-Wextra', '-Werror',
         *includes, *cflags, '-c', str(HERE / 'alvidaa/shell.cpp'), '-o', str(shell_obj)],
        check=True, timeout=60,
    )
    binary = build_dir / name
    subprocess.run(
        ['c++', '-std=c++11', '-D_POSIX_C_SOURCE=200809L', '-O2', '-Wall', '-Wextra', '-Werror',
         *includes, str(bench_cpp), str(shell_obj), str(raster_obj), *libs, '-lm', '-o', str(binary)],
        check=True, timeout=60,
    )
    return binary


def run_benchmark(ref_commit: str = None):
    with tempfile.TemporaryDirectory(prefix='fmtv-raster-bench-') as tmp:
        root = Path(tmp)
        build_dir = root / 'build'
        build_dir.mkdir(mode=0o700)
        assets_dir, catalog_path = generate_test_assets_and_catalog(root)

        cur_bin = compile_bench_binary(build_dir, 'cur', HERE / 'fmtv/raster.c', HERE / 'fmtv')
        cur_state = root / 'state-cur'
        cur_state.mkdir(mode=0o700)
        cur_out = subprocess.check_output([str(cur_bin), str(assets_dir), str(cur_state), str(catalog_path)],
                                          text=True, timeout=120)
        cur = json.loads(cur_out.strip().splitlines()[-1])

        ref = None
        if ref_commit:
            ref_bytes = subprocess.check_output(
                ['git', '-C', str(REPO_ROOT), 'show', f'{ref_commit}:backends/directfb-launcher/fmtv/raster.c'],
                timeout=30,
            )
            ref_c = build_dir / 'ref_raster.c'
            ref_c.write_bytes(ref_bytes)
            shutil.copy2(HERE / 'fmtv/raster.h', build_dir / 'raster.h')
            ref_bin = compile_bench_binary(build_dir, 'ref', ref_c, build_dir)
            ref_state = root / 'state-ref'
            ref_state.mkdir(mode=0o700)
            ref_out = subprocess.check_output([str(ref_bin), str(assets_dir), str(ref_state), str(catalog_path)],
                                              text=True, timeout=180)
            ref = json.loads(ref_out.strip().splitlines()[-1])

        rows = [
            ('Dock (cold)', 'dock_cold_ms'),
            ('Dock (warm nav avg)', 'dock_warm_ms'),
            ('Shortcuts (cold)', 'shortcuts_cold_ms'),
            ('Shortcuts (warm nav avg)', 'shortcuts_warm_ms'),
            ('Apps grid 28-app (cold)', 'apps_cold_ms'),
            ('Apps grid 28-app (warm nav avg)', 'apps_warm_ms'),
            ('Apps grid 28-app (full-screen scroll)', 'apps_scroll_ms'),
        ]
        print('fmtv/raster.c -O2 x86_64 benchmark (real alvidaa/shell.cpp, 28-app catalog):')
        if ref:
            print(f"{'Scenario':<38} {'Ref (' + ref_commit + ')':>14} {'Current':>12} {'Speedup':>10}")
            print('-' * 78)
            for label, key in rows:
                speedup = ref[key] / cur[key] if cur[key] > 0 else float('inf')
                print(f"{label:<38} {ref[key]:>11.3f} ms {cur[key]:>9.3f} ms {speedup:>9.2f}x")
        else:
            print(f"{'Scenario':<38} {'Current':>12}")
            print('-' * 52)
            for label, key in rows:
                print(f"{label:<38} {cur[key]:>9.3f} ms")


def main():
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument('--bench', action='store_true')
    parser.add_argument('--ref-commit', default=None)
    args, remaining = parser.parse_known_args()
    if args.bench:
        run_benchmark(args.ref_commit)
        return
    sys.argv = [sys.argv[0], *remaining]
    unittest.main()


if __name__ == '__main__':
    main()
