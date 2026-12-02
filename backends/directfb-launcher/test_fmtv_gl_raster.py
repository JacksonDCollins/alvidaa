#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Host surfaceless-EGL parity, invalidation, cap, lifecycle, ASan/UBSan, and benchmark suite for fmtv/gl_raster.c."""

import argparse
import json
import os
import re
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

CPU_WRAPPER_C = r'''
#define fmtv_raster_open cpu_fmtv_raster_open
#define fmtv_raster_open_fd cpu_fmtv_raster_open_fd
#define fmtv_raster_images cpu_fmtv_raster_images
#define fmtv_raster_close cpu_fmtv_raster_close
#define fmtv_raster_draw cpu_fmtv_raster_draw
#define fmtv_raster_pixels cpu_fmtv_raster_pixels
#define fmtv_raster_revision cpu_fmtv_raster_revision
#define fmtv_raster_missing cpu_fmtv_raster_missing
#define fmtv_raster_test_stats cpu_fmtv_raster_test_stats
#define fmtv_raster_attach_window cpu_fmtv_raster_attach_window
#define fmtv_raster_detach_window cpu_fmtv_raster_detach_window
#define fmtv_raster_on_window cpu_fmtv_raster_on_window
#define fmtv_raster_note_present cpu_fmtv_raster_note_present
#include "raster.c"
'''

TEST_HARNESS_CPP = r'''
#include "alvidaa/shell.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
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
#include "fmtv/gl_raster.h"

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

struct fmtv_raster *cpu_fmtv_raster_open_fd(int assets);
int cpu_fmtv_raster_images(struct fmtv_raster *r, int directory);
void cpu_fmtv_raster_close(struct fmtv_raster *r);
int cpu_fmtv_raster_draw(struct fmtv_raster *r, const unsigned char *data, size_t length);
const uint32_t *cpu_fmtv_raster_pixels(const struct fmtv_raster *r);
unsigned cpu_fmtv_raster_revision(const struct fmtv_raster *r);
unsigned cpu_fmtv_raster_missing(const struct fmtv_raster *r);
void cpu_fmtv_raster_test_stats(const struct fmtv_raster *r, struct fmtv_raster_stats *out);
}

static const size_t PIXEL_COUNT = 1920u * 1080u;
static const size_t FRAME_BYTES = PIXEL_COUNT * 4u;

// GPU rasters draw onto a pbuffer standing in for the launcher window; FMTV_RASTER_TEST builds read
// each frame back into fmtv_raster_pixels() just before the swap, for comparison with the CPU.
static struct fmtv_raster *gpu_open(int assets) {
    struct fmtv_raster *r = __real_fmtv_raster_open_fd(assets);
    if (r) fmtv_raster_attach_window(r, fmtv_gl_test_pbuffer_window());
    return r;
}

struct DiffMetrics {
    int max_diff = 0;
    double mean_abs_diff = 0.0;
    int p999_diff = 0;
    size_t bad_alpha = 0;
};

static DiffMetrics compute_diff(const uint32_t *gpu, const uint32_t *cpu) {
    DiffMetrics m{};
    uint64_t hist[256] = {};
    uint64_t sum_abs = 0;
    for (size_t i = 0; i < PIXEL_COUNT; i++) {
        uint32_t g = gpu[i];
        uint32_t c = cpu[i];
        if ((g >> 24) != 0xFFu) m.bad_alpha++;
        int dr = std::abs(static_cast<int>((g >> 16) & 0xFFu) - static_cast<int>((c >> 16) & 0xFFu));
        int dg = std::abs(static_cast<int>((g >> 8) & 0xFFu) - static_cast<int>((c >> 8) & 0xFFu));
        int db = std::abs(static_cast<int>(g & 0xFFu) - static_cast<int>(c & 0xFFu));
        int pm = std::max(dr, std::max(dg, db));
        if (pm > m.max_diff) m.max_diff = pm;
        sum_abs += static_cast<uint64_t>(dr + dg + db);
        hist[pm]++;
    }
    m.mean_abs_diff = static_cast<double>(sum_abs) / static_cast<double>(PIXEL_COUNT * 3u);
    uint64_t target = (PIXEL_COUNT * 999ULL) / 1000ULL;
    uint64_t cum = 0;
    for (int v = 0; v < 256; v++) {
        cum += hist[v];
        if (cum >= target) {
            m.p999_diff = v;
            break;
        }
    }
    return m;
}

static void assert_parity(const uint32_t *gpu, const uint32_t *cpu,
                          int max_diff_limit, double mean_abs_limit, int p999_limit,
                          const char *label) {
    DiffMetrics m = compute_diff(gpu, cpu);
    if (m.bad_alpha != 0 || m.max_diff > max_diff_limit ||
        m.mean_abs_diff >= mean_abs_limit || m.p999_diff > p999_limit) {
        std::fprintf(stderr,
                     "PARITY FAIL [%s]: bad_alpha=%zu max_diff=%d (limit %d) "
                     "mean_abs=%.5f (limit %.5f) p99.9=%d (limit %d)\n",
                     label, m.bad_alpha, m.max_diff, max_diff_limit,
                     m.mean_abs_diff, mean_abs_limit, m.p999_diff, p999_limit);
        std::abort();
    }
}

static void assert_gpu_active(const struct fmtv_raster *r, const char *label) {
    struct fmtv_gl_stats gst{};
    fmtv_raster_gl_test_stats(r, &gst);
    if (gst.active != 1 || gst.window != 1 || gst.frames_gpu == 0) {
        std::fprintf(stderr,
                     "GPU INACTIVE [%s]: active=%d window=%d frames_gpu=%u\n",
                     label, gst.active, gst.window, gst.frames_gpu);
        std::abort();
    }
}

static void check_gpu_vs_fresh_and_cpu(const struct fmtv_raster *r,
                                       const unsigned char *data, size_t length,
                                       int assets_fd, int images_fd,
                                       const std::string &prev_lang,
                                       struct fmtv_raster *cpu_r,
                                       int max_diff_limit, double mean_abs_limit, int p999_limit,
                                       const char *label, bool check_fresh = true) {
    assert_gpu_active(r, label);

    if (cpu_r) {
        int crc = cpu_fmtv_raster_draw(cpu_r, data, length);
        if (crc != 0) {
            std::fprintf(stderr, "CPU draw failed (%d) at %s\n", crc, label);
            std::abort();
        }
        if (fmtv_raster_revision(r) != cpu_fmtv_raster_revision(cpu_r)) {
            std::fprintf(stderr, "Revision mismatch at %s: %u vs %u\n",
                         label, fmtv_raster_revision(r), cpu_fmtv_raster_revision(cpu_r));
            std::abort();
        }
        if (fmtv_raster_missing(r) != cpu_fmtv_raster_missing(cpu_r)) {
            std::fprintf(stderr, "MissingGlyphs mismatch at %s: %u vs %u\n",
                         label, fmtv_raster_missing(r), cpu_fmtv_raster_missing(cpu_r));
            std::abort();
        }
        assert_parity(fmtv_raster_pixels(r), cpu_fmtv_raster_pixels(cpu_r),
                      max_diff_limit, mean_abs_limit, p999_limit, label);
    }

    if (check_fresh) {
        struct fmtv_raster *fresh = gpu_open(assets_fd);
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
            std::fprintf(stderr, "Fresh GPU draw failed (%d) at %s\n", frc, label);
            std::abort();
        }
        assert_gpu_active(fresh, label);
        if (memcmp(fmtv_raster_pixels(r), fmtv_raster_pixels(fresh), FRAME_BYTES) != 0) {
            DiffMetrics dm = compute_diff(fmtv_raster_pixels(r), fmtv_raster_pixels(fresh));
            std::fprintf(stderr,
                         "Fresh GPU vs Incremental GPU mismatch at %s (rev=%u): max=%d mean=%.6f\n",
                         label, fmtv_raster_revision(r), dm.max_diff, dm.mean_abs_diff);
            std::abort();
        }
        if (fmtv_raster_revision(r) != fmtv_raster_revision(fresh) ||
            fmtv_raster_missing(r) != fmtv_raster_missing(fresh)) {
            std::fprintf(stderr, "Fresh GPU metadata mismatch at %s\n", label);
            std::abort();
        }
        __real_fmtv_raster_close(fresh);
    }
}

struct Monitor {
    bool wrap_active = false;
    bool verify_parity = true;
    struct fmtv_raster *tracked = nullptr;
    struct fmtv_raster *cpu = nullptr;
    int assets_fd = -1;
    int images_fd = -1;
    unsigned frames = 0;
};

static Monitor g_mon;

extern "C" {
struct fmtv_raster *__wrap_fmtv_raster_open_fd(int assets) {
    struct fmtv_raster *r = gpu_open(assets);
    if (g_mon.wrap_active && r) {
        g_mon.tracked = r;
        g_mon.assets_fd = fcntl(assets, F_DUPFD_CLOEXEC, 3);
        assert(g_mon.assets_fd >= 0);
        g_mon.images_fd = -1;
        g_mon.cpu = cpu_fmtv_raster_open_fd(assets);
        assert(g_mon.cpu != nullptr);
    }
    return r;
}

int __wrap_fmtv_raster_images(struct fmtv_raster *r, int directory) {
    int rc = __real_fmtv_raster_images(r, directory);
    if (g_mon.wrap_active && r == g_mon.tracked && rc == 0) {
        if (g_mon.images_fd >= 0) close(g_mon.images_fd);
        g_mon.images_fd = fcntl(directory, F_DUPFD_CLOEXEC, 3);
        assert(g_mon.images_fd >= 0);
        assert(cpu_fmtv_raster_images(g_mon.cpu, directory) == 0);
    }
    return rc;
}

void __wrap_fmtv_raster_close(struct fmtv_raster *r) {
    if (g_mon.wrap_active && r == g_mon.tracked) {
        if (g_mon.cpu) {
            cpu_fmtv_raster_close(g_mon.cpu);
            g_mon.cpu = nullptr;
        }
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
        check_gpu_vs_fresh_and_cpu(r, data, length, g_mon.assets_fd, g_mon.images_fd, "",
                                   g_mon.cpu, 16, 0.35, 4, label, true);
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

static int run_synthetic_parity(const char *assets_path, const char *images_path) {
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int images = open(images_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && images >= 0);

    write_fra1(images, "photo_opaque1to1.rgba", 320, 240, 3, false);
    write_fra1(images, "photo_kenburns.rgba", 640, 480, 11, true);

    struct fmtv_raster *r = gpu_open(assets);
    assert(r != nullptr);
    assert(__real_fmtv_raster_images(r, images) == 0);
    struct fmtv_raster *cpu_r = cpu_fmtv_raster_open_fd(assets);
    assert(cpu_r != nullptr);
    assert(cpu_fmtv_raster_images(cpu_r, images) == 0);

    std::string active_lang;
    uint32_t rev = 1;
    auto step = [&](const FMTV2Builder &b, const std::string &next_lang,
                    int max_diff, double mean_lim, int p999_lim, const char *label) {
        int rc = __real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size());
        if (rc != 0) {
            std::fprintf(stderr, "GPU draw failed (%d) at %s\n", rc, label);
            std::abort();
        }
        check_gpu_vs_fresh_and_cpu(r, b.bytes.data(), b.bytes.size(), assets, images,
                                   active_lang, cpu_r, max_diff, mean_lim, p999_lim, label, true);
        active_lang = next_lang;
    };

    // 1. Opaque op==1 + rounded corners -> exact 0 max channel diff
    {
        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff101827u, 0);
        b.rect(100, 100, 400, 300, 0xffff3344u, 36);
        b.rect(600, 120, 120, 80, 0xff4488ffu, 90); // radius > w/2, h/2 clamp
        b.rect(320, 500, 300, 1, 0xffffffffu, 0);
        b.finish(rev++);
        step(b, active_lang, 0, 0.0001, 0, "opaque-op1-rounded");

        // Incremental dirty-rect update on opaque op==1
        b.reset();
        b.rect(0, 0, 1920, 1080, 0xff101827u, 0);
        b.rect(100, 100, 400, 300, 0xff22cc88u, 36);
        b.rect(600, 120, 120, 80, 0xff4488ffu, 90);
        b.rect(320, 500, 300, 1, 0xffffffffu, 0);
        b.finish(rev++);
        step(b, active_lang, 0, 0.0001, 0, "opaque-op1-rounded-dirty");

        // Revision-only identical frame -> last_dirty_count == 0
        b.finish(rev++);
        step(b, active_lang, 0, 0.0001, 0, "revision-only-noop");
        struct fmtv_raster_stats st{};
        fmtv_raster_test_stats(r, &st);
        assert(st.last_dirty_count == 0);
        assert(st.last_dirty_area == 0);
        assert(fmtv_raster_revision(r) == rev - 1);
    }

    // 2. op==8 gradients, op==2/6/7 text (LTR/RTL/variable weight/newlines/>256 B/missingGlyphs),
    //    1:1 opaque op==3 -> max_diff <= 2, alpha == 0xFF
    {
        std::string long_str;
        for (int i = 0; i < 20; i++) long_str += "Alvidaa-0123456789 ";
        long_str += "\xF0\x90\x90\x90"; // > 360 bytes with missing glyph
        assert(long_str.size() > 256);

        const std::string miss2 = "A\xF0\x90\x90\x80\xF0\x90\x90\x81Z";
        const std::string rtl_ar = "\xd8\xa7\xd9\x84\xd8\xb9\xd8\xb1\xd8\xa8\xd9\x8a\xd8\xa9";
        const std::string rtl_he = "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d 123";

        FMTV2Builder b;
        b.grad(0, 0, 1920, 1080, 0xff112233u, 0xff221133u, 0);
        b.grad(100, 80, 420, 260, 0x9022cc88u, 0x401144aau, 32);
        b.img("photo_opaque1to1", 1450, 80, 320, 240, 0, 0); // 1:1 opaque op==3
        b.lang("en");
        b.text(2, "Multi\nLine\nLTR Weight 300", 100, 380, 500, 200, 0xfff8fafcu, 32, 300);
        b.text(6, "Centered Heavy 800", 620, 380, 500, 60, 0xff60a5fau, 34, 800);
        b.text(7, "Right Medium 500", 1150, 380, 600, 60, 0xff34d399u, 32, 500);
        b.lang("ar");
        b.text(7, rtl_ar, 1150, 460, 600, 60, 0xffffe082u, 32, 400);
        b.lang("he");
        b.text(6, rtl_he, 620, 460, 500, 60, 0xffa5f3fcu, 32, 600);
        b.lang("en");
        b.text(2, miss2, 100, 600, 400, 60, 0xffffffffu, 32, 500);
        b.text(6, long_str, 100, 700, 1720, 60, 0xffe2e8f0u, 24, 500);
        b.text(7, long_str, 100, 780, 1720, 60, 0xfffbbf24u, 22, 400);
        b.finish(rev++);
        step(b, "en", 2, 0.5, 2, "grad-text-1to1-op3");

        // Dirty update touching missing glyphs & >256 B text in two rects
        b.rect(120, 710, 80, 40, 0x80ff0000u, 4);
        b.rect(1400, 710, 80, 40, 0x8000ff00u, 4);
        b.finish(rev++);
        step(b, "en", 2, 0.5, 2, "grad-text-1to1-op3-dirty");
    }

    // 3. Scaled/rounded/tinted op==3 + Ken Burns op==5 -> max_diff <= 8, mean_abs_diff < 0.5, alpha == 0xFF
    {
        FMTV2Builder b;
        b.img("wallpaper", 0, 0, 1920, 1080, 0, 0);
        b.img("icon_netflix", 100, 100, 180, 120, 0, 0);               // contain
        b.img("icon_youtube", 320, 100, 180, 120, 0, 24);              // contain + radius
        b.img("symbol_apps", 540, 100, 180, 120, 0x80ff4488u, 256);    // cover + translucent tint
        b.img("art_gamepad-2", 760, 100, 220, 140, 0xffffffffu, 256 | 28); // cover + radius + white tint
        b.anim_photo("photo_kenburns", 100, 300, 640, 360, 255, 20, 10);
        b.anim_photo("photo_kenburns", 800, 300, 640, 360, 140, 60, 85);
        b.finish(rev++);
        step(b, active_lang, 8, 0.5, 4, "scaled-tinted-op3-kenburns-1");

        b.reset();
        b.img("wallpaper", 0, 0, 1920, 1080, 0, 0);
        b.img("icon_netflix", 100, 100, 180, 120, 0, 0);
        b.img("icon_youtube", 320, 100, 180, 120, 0, 24);
        b.img("symbol_apps", 540, 100, 180, 120, 0x80ff4488u, 256);
        b.img("art_gamepad-2", 760, 100, 220, 140, 0xffffffffu, 256 | 28);
        b.anim_photo("photo_kenburns", 100, 300, 640, 360, 200, 45, 50);
        b.anim_photo("photo_kenburns", 800, 300, 640, 360, 255, 75, 95);
        b.finish(rev++);
        step(b, active_lang, 8, 0.5, 4, "scaled-tinted-op3-kenburns-2");
    }

    cpu_fmtv_raster_close(cpu_r);
    __real_fmtv_raster_close(r);
    close(assets);
    close(images);
    std::printf("synthetic_parity passed\n");
    return 0;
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
        for (int i = 0; i < 6; i++) press(alvidaa::Right);
        render();
        press(alvidaa::Left);
        render();
        press(alvidaa::Home);
        render();

        // 2. Shortcuts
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

        // Toast appear/disappear
        press(alvidaa::Select);
        render();
        now += 2600;
        ui.tick(now, wall + static_cast<int64_t>(now));
        render();

        // 4. Settings & Keyboard
        press(alvidaa::Back);
        for (int i = 0; i < 7; i++) press(alvidaa::Right);
        press(alvidaa::Select);
        render();
        press(alvidaa::Down);
        press(alvidaa::Select);
        render();
        press(alvidaa::Select);
        render();
        press(alvidaa::Right);
        render();
        press(alvidaa::Back);
        press(alvidaa::Down);
        press(alvidaa::Select);
        render();
        press(alvidaa::Select);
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

static int run_invalidation_tests(const char *assets_path, const char *dir1_path, const char *dir2_path) {
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int dir1 = open(dir1_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int dir2 = open(dir2_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && dir1 >= 0 && dir2 >= 0);

    write_fra1(dir1, "photo_bg.rgba", 320, 240, 1, false);
    write_fra1(dir1, "photo_swap.rgba", 200, 150, 2, false);
    write_fra1(dir2, "photo_swap.rgba", 200, 150, 99, false);

    struct fmtv_raster *r = gpu_open(assets);
    assert(r != nullptr);
    assert(__real_fmtv_raster_images(r, dir1) == 0);
    struct fmtv_raster *cpu_r = cpu_fmtv_raster_open_fd(assets);
    assert(cpu_r != nullptr);
    assert(cpu_fmtv_raster_images(cpu_r, dir1) == 0);

    uint32_t rev = 1;
    FMTV2Builder b;
    b.rect(0, 0, 1920, 1080, 0xff101827u, 0);
    b.img("photo_bg", 100, 100, 320, 240, 0, 0);
    b.img("photo_swap", 500, 100, 200, 150, 0, 0);
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    check_gpu_vs_fresh_and_cpu(r, b.bytes.data(), b.bytes.size(), assets, dir1, "",
                               cpu_r, 8, 0.5, 4, "gpu-inv-initial", true);

    std::vector<uint32_t> frame1_px(fmtv_raster_pixels(r), fmtv_raster_pixels(r) + PIXEL_COUNT);

    // 1. Atomic rename of photo_bg.rgba with identical FMTV2 bytes (except revision)
    write_fra1(dir1, "photo_bg.rgba", 400, 300, 42, true);
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    check_gpu_vs_fresh_and_cpu(r, b.bytes.data(), b.bytes.size(), assets, dir1, "",
                               cpu_r, 8, 0.5, 4, "gpu-inv-atomic-rename", true);
    assert(memcmp(frame1_px.data(), fmtv_raster_pixels(r), FRAME_BYTES) != 0);

    // 2. Deletion of photo_bg.rgba -> returns 0 and reverts cleanly
    assert(unlinkat(dir1, "photo_bg.rgba", 0) == 0);
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    check_gpu_vs_fresh_and_cpu(r, b.bytes.data(), b.bytes.size(), assets, dir1, "",
                               cpu_r, 8, 0.5, 4, "gpu-inv-deleted", true);
    assert(fmtv_raster_pixels(r)[150 * 1920 + 150] == 0xff101827u);

    // 3. Corrupt FRA1 -> returns -1, does NOT trigger GPU fallback, recovers cleanly
    write_fra1(dir1, "photo_bg.rgba", 320, 240, 7, false);
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    check_gpu_vs_fresh_and_cpu(r, b.bytes.data(), b.bytes.size(), assets, dir1, "",
                               cpu_r, 8, 0.5, 4, "gpu-inv-before-corrupt", true);

    write_corrupt_fra1(dir1, "photo_bg.rgba");
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == -1);
    assert(cpu_fmtv_raster_draw(cpu_r, b.bytes.data(), b.bytes.size()) == -1);
    assert_gpu_active(r, "gpu-inv-after-corrupt-err");

    write_fra1(dir1, "photo_bg.rgba", 320, 240, 77, false);
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    check_gpu_vs_fresh_and_cpu(r, b.bytes.data(), b.bytes.size(), assets, dir1, "",
                               cpu_r, 8, 0.5, 4, "gpu-inv-recovered", true);
    {
        struct fmtv_raster_stats st{};
        fmtv_raster_test_stats(r, &st);
        assert(st.last_dirty_count == 1 && st.last_dirty_area == 1920ULL * 1080ULL);
    }

    // 4. fmtv_raster_images() directory fd swap -> immediately serves dir2's photo_swap
    std::vector<uint32_t> before_swap(fmtv_raster_pixels(r), fmtv_raster_pixels(r) + PIXEL_COUNT);
    assert(__real_fmtv_raster_images(r, dir2) == 0);
    assert(cpu_fmtv_raster_images(cpu_r, dir2) == 0);
    b.finish(rev++);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    check_gpu_vs_fresh_and_cpu(r, b.bytes.data(), b.bytes.size(), assets, dir2, "",
                               cpu_r, 8, 0.5, 4, "gpu-inv-dir-swap", true);
    assert(memcmp(before_swap.data(), fmtv_raster_pixels(r), FRAME_BYTES) != 0);

    cpu_fmtv_raster_close(cpu_r);
    __real_fmtv_raster_close(r);
    close(assets);
    close(dir1);
    close(dir2);
    std::printf("invalidation_tests passed\n");
    return 0;
}

static int run_gpu_caps_and_atlas(const char *assets_path, const char *images_path) {
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int images = open(images_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && images >= 0);

    // 72 distinct small photos (64x64 = 16 KiB each) -> hits MAX_GL_TEX_ENTRIES (64)
    for (int i = 0; i < 72; i++) {
        char name[64];
        std::snprintf(name, sizeof name, "photo_small_%02d.rgba", i);
        write_fra1(images, name, 64, 64, static_cast<uint32_t>(i + 101), false);
    }
    // 32 distinct large photos (640x400 = 1,024,000 B each -> 32 MiB > 24 MiB) -> hits MAX_GL_TEX_BYTES
    for (int i = 0; i < 32; i++) {
        char name[64];
        std::snprintf(name, sizeof name, "photo_big_%02d.rgba", i);
        write_fra1(images, name, 640, 400, static_cast<uint32_t>(i + 1), false);
    }

    struct fmtv_raster *r = gpu_open(assets);
    assert(r != nullptr);
    assert(__real_fmtv_raster_images(r, images) == 0);
    struct fmtv_raster *cpu_r = cpu_fmtv_raster_open_fd(assets);
    assert(cpu_r != nullptr);
    assert(cpu_fmtv_raster_images(cpu_r, images) == 0);

    uint32_t rev = 1;
    auto check_tex_caps = [&]() {
        struct fmtv_gl_stats gst{};
        fmtv_raster_gl_test_stats(r, &gst);
        assert(gst.active == 1 );
        assert(gst.tex_entries <= 64u);
        assert(gst.tex_bytes <= 24u * 1024u * 1024u);
        return gst;
    };

    // 1. Entry cap (72 small photos -> capped at 64 entries)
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
        check_tex_caps();
    }
    {
        struct fmtv_gl_stats gst = check_tex_caps();
        assert(gst.tex_entries == 64u);
    }

    // 2. Byte cap (32 x 1,024,000 B photos -> capped <= 24 MiB, < 64 entries)
    for (int batch = 0; batch < 8; batch++) {
        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff000000u, 0);
        for (int k = 0; k < 4; k++) {
            char key[64];
            std::snprintf(key, sizeof key, "photo_big_%02d", batch * 4 + k);
            b.img(key, static_cast<uint32_t>(k * 400), 100, 320, 200, 0, 0);
        }
        b.finish(rev++);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        check_tex_caps();
    }
    {
        struct fmtv_gl_stats gst = check_tex_caps();
        assert(gst.tex_bytes <= 24u * 1024u * 1024u);
        assert(gst.tex_bytes >= 20u * 1024u * 1024u);
        assert(gst.tex_entries > 0 && gst.tex_entries <= 25u);
    }

    // 3. Glyph atlas stress: many sizes/weights/codepoints until atlas_gen > 0
    std::string ascii_chars;
    for (int ch = 33; ch <= 122; ch++) ascii_chars.push_back(static_cast<char>(ch));
    unsigned observed_gen = 0;
    for (int s = 0; s < 16; s++) {
        uint32_t sz = static_cast<uint32_t>(110 + (s / 2) * 4);
        uint32_t wt = (s % 2 == 0) ? 400u : 700u;
        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff0d1117u, 0);
        b.text(2, ascii_chars.substr(0, 45), 20, 40, 1880, 220, 0xfff8fafcu, sz, wt);
        b.text(2, ascii_chars.substr(45, 45), 20, 300, 1880, 220, 0xff93c5fdu, sz, wt);
        b.finish(rev++);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        struct fmtv_gl_stats gst{};
        fmtv_raster_gl_test_stats(r, &gst);
        assert(gst.active == 1 );
        assert(gst.glyph_entries <= 2048u);
        observed_gen = gst.atlas_gen;
        if (observed_gen > 0) break;
    }
    assert(observed_gen > 0);

    // Verify rendered text after atlas reset matches CPU within max_diff <= 2
    {
        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff0f172au, 0);
        b.text(2, "Post-reset left text 0123456789", 80, 100, 900, 80, 0xfff8fafcu, 42, 400);
        b.text(6, "Post-reset centered 700", 400, 240, 1000, 80, 0xff60a5fau, 48, 700);
        b.text(7, "Post-reset right 500", 800, 400, 1000, 80, 0xff34d399u, 36, 500);
        b.finish(rev++);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        assert(cpu_fmtv_raster_draw(cpu_r, b.bytes.data(), b.bytes.size()) == 0);
        assert_gpu_active(r, "post-atlas-reset");
        assert_parity(fmtv_raster_pixels(r), cpu_fmtv_raster_pixels(cpu_r), 2, 0.5, 2, "post-atlas-reset");
    }

    cpu_fmtv_raster_close(cpu_r);
    __real_fmtv_raster_close(r);
    close(assets);
    close(images);
    std::printf("gpu_caps_and_atlas passed (atlas_gen=%u)\n", observed_gen);
    return 0;
}

static int run_lifecycle_and_failure(const char *assets_path, const char *images_path,
                                      const char *state_path, const char *catalog_json_path) {
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int images = open(images_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int state = open(state_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && images >= 0 && state >= 0);

    write_fra1(images, "photo_life.rgba", 300, 200, 5, true);

    // 1. Repeated open/draw/close suspend/resume cycles (5 cycles)
    for (int cycle = 0; cycle < 5; cycle++) {
        struct fmtv_raster *r = gpu_open(assets);
        struct fmtv_raster *cpu = cpu_fmtv_raster_open_fd(assets);
        assert(r != nullptr && cpu != nullptr);
        assert(__real_fmtv_raster_images(r, images) == 0);
        assert(cpu_fmtv_raster_images(cpu, images) == 0);

        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff111827u, 0);
        b.img("icon_netflix", 100, 100, 128, 128, 0, 20);
        b.anim_photo("photo_life", 300, 100, 400, 300, 200, 25, static_cast<uint32_t>(cycle * 15));
        b.text(2, "Lifecycle cycle text", 100, 500, 600, 60, 0xffffffffu, 32, 600);
        b.finish(static_cast<uint32_t>(cycle + 1));

        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        assert(cpu_fmtv_raster_draw(cpu, b.bytes.data(), b.bytes.size()) == 0);
        assert_gpu_active(r, "lifecycle-cycle");
        assert_parity(fmtv_raster_pixels(r), cpu_fmtv_raster_pixels(cpu), 8, 0.5, 4, "lifecycle-cycle");

        cpu_fmtv_raster_close(cpu);
        __real_fmtv_raster_close(r);
    }

    // 2. Simultaneous dual fmtv_raster instances drawing interleaved frames
    {
        struct fmtv_raster *r1 = gpu_open(assets);
        struct fmtv_raster *r2 = gpu_open(assets);
        struct fmtv_raster *c1 = cpu_fmtv_raster_open_fd(assets);
        struct fmtv_raster *c2 = cpu_fmtv_raster_open_fd(assets);
        assert(r1 && r2 && c1 && c2);
        assert(__real_fmtv_raster_images(r1, images) == 0);
        assert(__real_fmtv_raster_images(r2, images) == 0);
        assert(cpu_fmtv_raster_images(c1, images) == 0);
        assert(cpu_fmtv_raster_images(c2, images) == 0);

        FMTV2Builder b1, b2;
        b1.rect(0, 0, 1920, 1080, 0xff091526u, 0);
        b1.rect(100, 100, 300, 200, 0xffef4444u, 24);
        b1.text(2, "Instance One", 120, 140, 260, 60, 0xffffffffu, 30, 700);
        b1.finish(1);

        b2.grad(0, 0, 1920, 1080, 0xff1e293bu, 0xff0f172au, 0);
        b2.img("icon_youtube", 400, 200, 240, 180, 0, 16);
        b2.text(6, "Instance Two", 300, 420, 440, 60, 0xff38bdf8u, 34, 500);
        b2.finish(1);

        assert(__real_fmtv_raster_draw(r1, b1.bytes.data(), b1.bytes.size()) == 0);
        assert(cpu_fmtv_raster_draw(c1, b1.bytes.data(), b1.bytes.size()) == 0);
        assert(__real_fmtv_raster_draw(r2, b2.bytes.data(), b2.bytes.size()) == 0);
        assert(cpu_fmtv_raster_draw(c2, b2.bytes.data(), b2.bytes.size()) == 0);

        // Interleave second round on both
        b1.rect(500, 100, 200, 150, 0xff10b981u, 12);
        b1.finish(2);
        b2.rect(800, 300, 220, 120, 0xfff59e0bu, 20);
        b2.finish(2);

        assert(__real_fmtv_raster_draw(r1, b1.bytes.data(), b1.bytes.size()) == 0);
        assert(cpu_fmtv_raster_draw(c1, b1.bytes.data(), b1.bytes.size()) == 0);
        assert(__real_fmtv_raster_draw(r2, b2.bytes.data(), b2.bytes.size()) == 0);
        assert(cpu_fmtv_raster_draw(c2, b2.bytes.data(), b2.bytes.size()) == 0);

        assert_gpu_active(r1, "dual-r1");
        assert_gpu_active(r2, "dual-r2");
        assert_parity(fmtv_raster_pixels(r1), cpu_fmtv_raster_pixels(c1), 2, 0.5, 2, "dual-r1");
        assert_parity(fmtv_raster_pixels(r2), cpu_fmtv_raster_pixels(c2), 8, 0.5, 4, "dual-r2");

        // Close r1 first; r2 must keep working via refcounted EGLDisplay
        __real_fmtv_raster_close(r1);
        cpu_fmtv_raster_close(c1);

        b2.rect(800, 300, 220, 120, 0xff6366f1u, 20);
        b2.finish(3);
        assert(__real_fmtv_raster_draw(r2, b2.bytes.data(), b2.bytes.size()) == 0);
        assert(cpu_fmtv_raster_draw(c2, b2.bytes.data(), b2.bytes.size()) == 0);
        assert_gpu_active(r2, "dual-r2-after-r1-close");
        assert_parity(fmtv_raster_pixels(r2), cpu_fmtv_raster_pixels(c2), 8, 0.5, 4, "dual-r2-after-r1-close");

        __real_fmtv_raster_close(r2);
        cpu_fmtv_raster_close(c2);
    }

    // 3. Mid-frame GPU fault -> the draw fails, the pixels are untouched, later draws fail too
    {
        struct fmtv_raster *r = gpu_open(assets);
        assert(r);

        FMTV2Builder b;
        b.rect(0, 0, 1920, 1080, 0xff112233u, 0);
        b.rect(100, 100, 300, 200, 0xff336699u, 20);
        b.text(2, "Before fault", 120, 140, 260, 60, 0xffffffffu, 28, 500);
        b.finish(1);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        assert_gpu_active(r, "pre-fault");
        std::vector<uint32_t> shown(fmtv_raster_pixels(r), fmtv_raster_pixels(r) + PIXEL_COUNT);

        fmtv_raster_gl_test_fail(r, 2);
        b.rect(120, 140, 260, 80, 0xaa22cc88u, 16);
        b.img("icon_netflix", 500, 100, 160, 160, 0, 24);
        b.finish(2);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == -1);

        struct fmtv_gl_stats gst{};
        fmtv_raster_gl_test_stats(r, &gst);
        assert(gst.active == 0 && !fmtv_raster_on_window(r));
        assert(memcmp(fmtv_raster_pixels(r), shown.data(), FRAME_BYTES) == 0);

        b.rect(800, 400, 200, 100, 0xffcc4422u, 10);
        b.finish(3);
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == -1);
        assert(memcmp(fmtv_raster_pixels(r), shown.data(), FRAME_BYTES) == 0);
        __real_fmtv_raster_close(r);
    }

    // 4. Shell suspend/resume cycles on live GPU
    {
        std::string catalog_json = read_file_str(catalog_json_path);
        g_mon = Monitor{};
        g_mon.wrap_active = true;
        g_mon.verify_parity = false;
        alvidaa::Shell ui(assets, state);
        uint64_t now = 1000;
        const int64_t wall = 1800000000000;
        for (int c = 0; c < 3; c++) {
            ui.resume(now, wall);
            if (c == 0) assert(ui.catalog(catalog_json));
            assert(ui.render());
            assert_gpu_active(g_mon.tracked, "shell-lifecycle");
            now += 20;
            ui.key(alvidaa::Down, true, now);
            ui.key(alvidaa::Down, false, now + 1);
            now += 350;
            ui.tick(now, wall + static_cast<int64_t>(now));
            assert(ui.render());
            assert(ui.suspend());
        }
        g_mon.wrap_active = false;
    }

    close(assets);
    close(images);
    close(state);
    std::printf("lifecycle_and_failure passed\n");
    return 0;
}

static int run_gpu_disabled(const char *assets_path, const char *images_path,
                            const char *state_path, const char *catalog_json_path) {
    assert(setenv("ALVIDAA_GPU", "0", 1) == 0);
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int images = open(images_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int state = open(state_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && images >= 0 && state >= 0);

    write_fra1(images, "photo_off.rgba", 320, 240, 17, true);

    struct fmtv_raster *r = gpu_open(assets);
    struct fmtv_raster *cpu = cpu_fmtv_raster_open_fd(assets);
    assert(r && cpu);
    assert(__real_fmtv_raster_images(r, images) == 0);
    assert(cpu_fmtv_raster_images(cpu, images) == 0);

    FMTV2Builder b;
    b.grad(0, 0, 1920, 1080, 0xff112233u, 0xff221133u, 0);
    b.img("icon_netflix", 100, 100, 180, 120, 0, 24);
    b.anim_photo("photo_off", 400, 200, 640, 360, 200, 30, 50);
    b.text(6, "ALVIDAA_GPU=0", 200, 700, 800, 60, 0xffffffffu, 36, 700);
    b.finish(1);

    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    assert(cpu_fmtv_raster_draw(cpu, b.bytes.data(), b.bytes.size()) == 0);

    struct fmtv_gl_stats gst{};
    fmtv_raster_gl_test_stats(r, &gst);
    assert(gst.active == 0 && gst.frames_gpu == 0 );
    assert(memcmp(fmtv_raster_pixels(r), cpu_fmtv_raster_pixels(cpu), FRAME_BYTES) == 0);

    cpu_fmtv_raster_close(cpu);
    __real_fmtv_raster_close(r);

    // Also run Shell suspend/resume cycles under ALVIDAA_GPU=0 for LSan coverage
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
    close(images);
    close(state);
    std::printf("gpu_disabled passed\n");
    return 0;
}

// The GPU renderer on a pbuffer standing in for the launcher's DirectFB window.
static void draw_both(struct fmtv_raster *r, struct fmtv_raster *cpu, const FMTV2Builder &b) {
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
    assert(cpu_fmtv_raster_draw(cpu, b.bytes.data(), b.bytes.size()) == 0);
}

static int run_window(const char *assets_path, const char *images_path,
                      const char *state_path, const char *catalog_json_path) {
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int images = open(images_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int state = open(state_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && images >= 0 && state >= 0);
    write_fra1(images, "photo_window.rgba", 320, 240, 9, true);
    void *window = fmtv_gl_test_pbuffer_window();

    struct fmtv_raster *r = __real_fmtv_raster_open_fd(assets);
    struct fmtv_raster *cpu = cpu_fmtv_raster_open_fd(assets);
    assert(r && cpu);
    assert(__real_fmtv_raster_images(r, images) == 0);
    assert(cpu_fmtv_raster_images(cpu, images) == 0);
    fmtv_raster_attach_window(r, window);
    assert(!fmtv_raster_on_window(r));

    FMTV2Builder b;
    b.grad(0, 0, 1920, 1080, 0xff112233u, 0xff221133u, 0);
    b.rect(100, 100, 300, 200, 0xff336699u, 20);
    b.img("icon_netflix", 500, 100, 160, 160, 0, 24);
    b.anim_photo("photo_window", 800, 200, 640, 360, 200, 30, 50);
    b.text(2, "Window presentation", 120, 600, 900, 60, 0xffffffffu, 36, 600);
    b.finish(1);
    draw_both(r, cpu, b);
    struct fmtv_gl_stats gst{};
    fmtv_raster_gl_test_stats(r, &gst);
    assert(fmtv_raster_on_window(r) && gst.active == 1 && gst.window == 1 && gst.swaps == 1);
    // Atlas (icon) then the photo's own texture; the text joins the last batch.
    assert(gst.last_draw_calls == 2);
    assert_parity(fmtv_raster_pixels(r), cpu_fmtv_raster_pixels(cpu), 8, 0.5, 4, "window-first");

    // Unchanged scene: no swap, the window still shows the frame.
    b.finish(2);
    draw_both(r, cpu, b);
    fmtv_raster_gl_test_stats(r, &gst);
    assert(fmtv_raster_on_window(r) && gst.swaps == 1 && gst.frames_gpu == 1);

    // Small change: still a full redraw and one swap.
    b.rect(120, 140, 260, 80, 0xaa22cc88u, 16);
    b.finish(3);
    draw_both(r, cpu, b);
    struct fmtv_raster_stats rst{};
    fmtv_raster_test_stats(r, &rst);
    fmtv_raster_gl_test_stats(r, &gst);
    assert(rst.last_dirty_area < 1920ull * 1080ull);
    assert(fmtv_raster_on_window(r) && gst.swaps == 2 && gst.last_draw_calls == 2);
    assert_parity(fmtv_raster_pixels(r), cpu_fmtv_raster_pixels(cpu), 8, 0.5, 4, "window-change");

    // Re-attach (a new surface on the same window): full redraw onto it.
    fmtv_raster_detach_window(r);
    fmtv_raster_gl_test_stats(r, &gst);
    assert(!fmtv_raster_on_window(r) && gst.window == 0 && gst.active == 1);
    fmtv_raster_attach_window(r, window);
    b.finish(4);
    draw_both(r, cpu, b);
    fmtv_raster_gl_test_stats(r, &gst);
    assert(fmtv_raster_on_window(r) && gst.window == 1 && gst.swaps == 3);
    assert_parity(fmtv_raster_pixels(r), cpu_fmtv_raster_pixels(cpu), 8, 0.5, 4, "window-reattached");
    cpu_fmtv_raster_close(cpu);
    __real_fmtv_raster_close(r);

    // Shell: render(window) presents on the window; suspend detaches before the window would go.
    {
        std::string catalog_json = read_file_str(catalog_json_path);
        g_mon = Monitor{};
        g_mon.wrap_active = true;
        g_mon.verify_parity = false;
        alvidaa::Shell ui(assets, state);
        uint64_t now = 1000;
        const int64_t wall = 1800000000000;
        for (int c = 0; c < 2; c++) {
            ui.resume(now, wall);
            if (c == 0) assert(ui.catalog(catalog_json));
            assert(ui.render(window) && ui.presentedOnWindow());
            now += 20;
            ui.key(alvidaa::Down, true, now);
            ui.key(alvidaa::Down, false, now + 1);
            now += 350;
            ui.tick(now, wall + static_cast<int64_t>(now));
            assert(ui.render(window) && ui.presentedOnWindow());
            fmtv_raster_gl_test_stats(g_mon.tracked, &gst);
            assert(gst.window == 1 && gst.swaps >= 1 && gst.swaps <= 2);
            assert(ui.suspend());
            assert(!ui.presentedOnWindow());
        }
        g_mon.wrap_active = false;
    }
    close(assets);
    close(images);
    close(state);
    std::printf("window passed\n");
    return 0;
}

// where: start (window surface creation fails), frame (failure right before the swap) or
// no-window (a draw with no window attached). The draw fails, no pixels are produced, and every
// later draw on that raster fails too.
static int run_gpu_fail(const char *assets_path, const char *where) {
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0);
    std::string w = where;
    struct fmtv_raster *r = __real_fmtv_raster_open_fd(assets);
    assert(r);
    if (w != "no-window") fmtv_raster_attach_window(r, fmtv_gl_test_pbuffer_window());

    FMTV2Builder b;
    b.rect(0, 0, 1920, 1080, 0xff112233u, 0);
    b.rect(100, 100, 300, 200, 0xff336699u, 20);
    b.text(2, "Before fault", 120, 140, 260, 60, 0xffffffffu, 28, 500);
    b.finish(1);
    std::vector<uint32_t> before(PIXEL_COUNT, 0u); // a fresh raster's pixels are zero
    if (w == "start") fmtv_raster_gl_test_fail(r, 1);
    if (w == "frame") {
        assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == 0);
        assert(fmtv_raster_on_window(r));
        memcpy(before.data(), fmtv_raster_pixels(r), FRAME_BYTES);
        fmtv_raster_gl_test_fail(r, 2);
        b.rect(120, 140, 260, 80, 0xaa22cc88u, 16);
        b.img("icon_netflix", 500, 100, 160, 160, 0, 24);
        b.finish(2);
    }
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == -1);
    struct fmtv_gl_stats gst{};
    fmtv_raster_gl_test_stats(r, &gst);
    assert(!fmtv_raster_on_window(r) && gst.active == 0);
    assert(memcmp(fmtv_raster_pixels(r), before.data(), FRAME_BYTES) == 0);

    // Later draws fail as well; the CPU never takes over.
    b.rect(800, 400, 200, 100, 0xffcc4422u, 10);
    b.finish(3);
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == -1);
    fmtv_raster_attach_window(r, fmtv_gl_test_pbuffer_window());
    assert(__real_fmtv_raster_draw(r, b.bytes.data(), b.bytes.size()) == -1);
    assert(!fmtv_raster_on_window(r));
    assert(memcmp(fmtv_raster_pixels(r), before.data(), FRAME_BYTES) == 0);
    fmtv_raster_detach_window(r);
    __real_fmtv_raster_close(r);
    close(assets);
    std::printf("gpu_fail %s passed\n", where);
    return 0;
}

static fmtv_gl_counts counts_now() {
    fmtv_gl_counts c{};
    fmtv_gl_test_counts(&c);
    return c;
}

static void print_counts(const char *label, const fmtv_gl_counts &a, const fmtv_gl_counts &b) {
    std::printf("%-14s draws=%u state=%u clears=%u tex_uploads=%u tex_allocs=%u tex_bytes=%llu vbo_uploads=%u vbo_bytes=%llu "
                "compiles=%u binaries=%u readbacks=%u readback_bytes=%llu prep_ms=%.2f\n", label,
                b.draw_calls - a.draw_calls, b.state_calls - a.state_calls, b.clears - a.clears, b.tex_uploads - a.tex_uploads,
                b.tex_allocs - a.tex_allocs, static_cast<unsigned long long>(b.tex_upload_bytes - a.tex_upload_bytes),
                b.buffer_uploads - a.buffer_uploads, static_cast<unsigned long long>(b.buffer_upload_bytes - a.buffer_upload_bytes),
                b.shader_compiles - a.shader_compiles, b.program_binaries - a.program_binaries, b.readbacks - a.readbacks,
                static_cast<unsigned long long>(b.readback_bytes - a.readback_bytes), static_cast<double>(b.prep_ns - a.prep_ns) / 1e6);
}

// CPU-side GL counts for the 28-app Apps grid: a cold first draw, one focus move, an unchanged
// frame, and the first draw after suspend/resume (the raster is reopened). Run with
// FMTV_TEST_NO_CAPTURE=1 so the test read-back does not count.
static int run_counts(const char *assets_path, const char *state_path, const char *catalog_json_path) {
    int assets = open(assets_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int state = open(state_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && state >= 0);
    std::string catalog_json = read_file_str(catalog_json_path);
    void *window = fmtv_gl_test_pbuffer_window();
    {
        alvidaa::Shell ui(assets, state);
        uint64_t now = 1000;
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
        press(alvidaa::Select); // the Apps grid, nothing drawn yet
        fmtv_gl_counts c0 = counts_now();
        assert(ui.render(window));
        fmtv_gl_counts c1 = counts_now();
        press(alvidaa::Right);
        assert(ui.render(window));
        fmtv_gl_counts c2 = counts_now();
        assert(ui.render(window));
        fmtv_gl_counts c3 = counts_now();
        print_counts("first-draw", c0, c1);
        print_counts("focus-move", c1, c2);
        print_counts("no-change", c2, c3);
        assert(c1.draw_calls - c0.draw_calls <= 4 && c2.draw_calls - c1.draw_calls <= 4);
        assert(c1.clears - c0.clears == 1 && c2.clears - c1.clears == 1 && c2.tex_uploads == c1.tex_uploads);
        assert(c2.buffer_uploads - c1.buffer_uploads == 1);
        assert(c3.draw_calls == c2.draw_calls && c3.clears == c2.clears && c3.state_calls == c2.state_calls);
        assert(c3.readbacks == 0);
        assert(ui.suspend());
        ui.resume(now, wall);
        fmtv_gl_counts c4 = counts_now();
        assert(ui.render(window));
        fmtv_gl_counts c5 = counts_now();
        print_counts("reopen-first", c4, c5);
        // The program comes back from the in-process binary when the driver offers one.
        assert(c5.program_binaries - c4.program_binaries == 1 ? c5.shader_compiles == c4.shader_compiles
                                                              : c5.shader_compiles - c4.shader_compiles == 2);
        assert(ui.suspend());
    }
    close(assets);
    close(state);
    std::printf("counts passed\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    std::string mode = argv[1];
    if (mode == "synthetic" && argc == 4) return run_synthetic_parity(argv[2], argv[3]);
    if (mode == "shell_tour" && argc == 5) return run_shell_tour(argv[2], argv[3], argv[4]);
    if (mode == "invalidation" && argc == 5) return run_invalidation_tests(argv[2], argv[3], argv[4]);
    if (mode == "caps" && argc == 4) return run_gpu_caps_and_atlas(argv[2], argv[3]);
    if (mode == "lifecycle" && argc == 6) return run_lifecycle_and_failure(argv[2], argv[3], argv[4], argv[5]);
    if (mode == "disabled" && argc == 6) return run_gpu_disabled(argv[2], argv[3], argv[4], argv[5]);
    if (mode == "window" && argc == 6) return run_window(argv[2], argv[3], argv[4], argv[5]);
    if (mode == "gpu_fail" && argc == 4) return run_gpu_fail(argv[2], argv[3]);
    if (mode == "counts" && argc == 5) return run_counts(argv[2], argv[3], argv[4]);
    return 2;
}
'''

BENCH_CPP = r'''
#include "alvidaa/shell.hpp"
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <unistd.h>
#include <vector>

extern "C" {
#include "fmtv/raster.h"
#include "fmtv/gl_raster.h"
}

// The GPU renderer needs a window: a pbuffer stands in (attach is a no-op for ALVIDAA_GPU=0).
static void *const g_window = fmtv_gl_test_pbuffer_window();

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

static void write_fra1(int dir_fd, const char *name, uint32_t w, uint32_t h) {
    int fd = openat(dir_fd, name, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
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
            uint32_t r = (x * 7u + y * 3u) & 255u;
            uint32_t g = (y * 11u + x) & 255u;
            uint32_t b = ((x ^ y) * 5u) & 255u;
            uint32_t px = 0xff000000u | (r << 16) | (g << 8) | b;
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
}

static double bench_kenburns(int assets, int images) {
    struct fmtv_raster *r = fmtv_raster_open_fd(assets);
    assert(r != nullptr);
    assert(fmtv_raster_images(r, images) == 0);
    fmtv_raster_attach_window(r, g_window);

    std::vector<unsigned char> buf(16 + 32 + 9, 0);
    memcpy(buf.data(), "FMTV2\0\0\0", 8);
    auto put32 = [&](size_t off, uint32_t v) {
        for (int i = 0; i < 4; i++) buf[off + i] = static_cast<unsigned char>((v >> (8 * i)) & 255);
    };
    const char key[] = "photo_kb1";
    put32(8, 1);
    put32(16, 5);
    put32(20, 0);
    put32(24, 0);
    put32(28, 1920);
    put32(32, 1080);
    put32(36, 255);
    put32(44, 9);
    memcpy(buf.data() + 48, key, 9);

    auto draw_kb = [&](uint32_t rev, uint32_t zoom, uint32_t pan) {
        put32(12, rev);
        put32(40, 256u | ((zoom & 255u) << 16) | ((pan & 255u) << 24));
        assert(fmtv_raster_draw(r, buf.data(), buf.size()) == 0);
    };

    // Warm up photo load/upload
    draw_kb(1, 10, 0);
    draw_kb(2, 12, 5);

    const int iters = 20;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; i++) {
        draw_kb(static_cast<uint32_t>(3 + i),
                static_cast<uint32_t>(15 + (i % 40)),
                static_cast<uint32_t>((i * 5) % 100));
    }
    auto t1 = std::chrono::steady_clock::now();
    fmtv_raster_close(r);
    double us = static_cast<double>(std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());
    return (us / 1000.0) / iters;
}

int main(int argc, char **argv) {
    if (argc != 5) return 2;
    std::string catalog_json = read_file_str(argv[4]);
    int assets = open(argv[1], O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int images = open(argv[2], O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    int state = open(argv[3], O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    assert(assets >= 0 && images >= 0 && state >= 0);

    write_fra1(images, "photo_kb1.rgba", 1920, 1080);

    {
        int pfd = openat(state, "alvidaa-prefs.json", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
        assert(pfd >= 0);
        const char prefs[] = "{\"alvidaa_favorites\":[\"netflix\",\"youtube\",\"prime\",\"disney\",\"42\"]}";
        assert(write(pfd, prefs, sizeof(prefs) - 1) == static_cast<ssize_t>(sizeof(prefs) - 1));
        close(pfd);
    }

    double dock_cold_ms = 0.0, dock_warm_ms = 0.0;
    double shortcuts_cold_ms = 0.0, shortcuts_warm_ms = 0.0;
    double apps_cold_ms = 0.0, apps_warm_ms = 0.0, apps_scroll_ms = 0.0;

    {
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
        assert(ui.render(g_window));
        dock_cold_ms = static_cast<double>(ui.lastRenderMicros()) / 1000.0;
        press(alvidaa::Right);
        assert(ui.render(g_window));
        double dock_warm_total = 0.0;
        const int dock_iters = 20;
        for (int i = 0; i < dock_iters; i++) {
            press((i % 2 == 0) ? alvidaa::Right : alvidaa::Left);
            assert(ui.render(g_window));
            dock_warm_total += static_cast<double>(ui.lastRenderMicros()) / 1000.0;
        }
        dock_warm_ms = dock_warm_total / dock_iters;

        // 2. Shortcuts cold + warm nav avg
        assert(ui.suspend());
        ui.resume(now, wall);
        press(alvidaa::Down);
        assert(ui.render(g_window));
        shortcuts_cold_ms = static_cast<double>(ui.lastRenderMicros()) / 1000.0;
        press(alvidaa::Right);
        assert(ui.render(g_window));
        double sc_warm_total = 0.0;
        const int sc_iters = 20;
        for (int i = 0; i < sc_iters; i++) {
            press((i % 6 < 3) ? alvidaa::Right : alvidaa::Left);
            assert(ui.render(g_window));
            sc_warm_total += static_cast<double>(ui.lastRenderMicros()) / 1000.0;
        }
        shortcuts_warm_ms = sc_warm_total / sc_iters;

        // 3. 28-app Apps grid cold + warm nav avg + full-screen scroll
        assert(ui.suspend());
        ui.resume(now, wall);
        press(alvidaa::Down);
        press(alvidaa::Select);
        assert(ui.render(g_window));
        apps_cold_ms = static_cast<double>(ui.lastRenderMicros()) / 1000.0;
        press(alvidaa::Right);
        assert(ui.render(g_window));
        double apps_warm_total = 0.0;
        const int apps_iters = 20;
        for (int i = 0; i < apps_iters; i++) {
            press((i % 2 == 0) ? alvidaa::Right : alvidaa::Left);
            assert(ui.render(g_window));
            apps_warm_total += static_cast<double>(ui.lastRenderMicros()) / 1000.0;
        }
        apps_warm_ms = apps_warm_total / apps_iters;

        press(alvidaa::Down);
        assert(ui.render(g_window));
        press(alvidaa::Down);
        assert(ui.render(g_window));
        double scroll_total = 0.0;
        const int scroll_iters = 10;
        for (int i = 0; i < scroll_iters; i++) {
            press((i % 2 == 0) ? alvidaa::Down : alvidaa::Up);
            assert(ui.render(g_window));
            scroll_total += static_cast<double>(ui.lastRenderMicros()) / 1000.0;
        }
        apps_scroll_ms = scroll_total / scroll_iters;
        assert(ui.suspend());
    }

    // 4. Full-screen 1920x1080 Ken Burns op==5 warm frame avg
    double kenburns_warm_ms = bench_kenburns(assets, images);

    close(assets);
    close(images);
    close(state);

    std::printf("{\"dock_cold_ms\":%.3f,\"dock_warm_ms\":%.3f,"
                "\"shortcuts_cold_ms\":%.3f,\"shortcuts_warm_ms\":%.3f,"
                "\"apps_cold_ms\":%.3f,\"apps_warm_ms\":%.3f,"
                "\"apps_scroll_ms\":%.3f,\"kenburns_warm_ms\":%.3f}\n",
                dock_cold_ms, dock_warm_ms,
                shortcuts_cold_ms, shortcuts_warm_ms,
                apps_cold_ms, apps_warm_ms,
                apps_scroll_ms, kenburns_warm_ms);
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


def compile_gl_test_binary(build_dir: Path, opt_flag: str = '-O2', extra_flags=None):
    cflags, libs = pkg_config_flags()
    extra = list(extra_flags or [])
    includes = ['-I' + str(HERE / 'emulator/include'), '-I' + str(HERE)]
    objs = []

    raster_obj = build_dir / 'raster_gl.o'
    subprocess.run(
        ['cc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', opt_flag, '-Wall', '-Wextra', '-Werror',
         '-DALVIDAA_FMTV_GL', '-DFMTV_RASTER_TEST', *extra, '-I' + str(HERE / 'fmtv'), *cflags,
         '-c', str(HERE / 'fmtv/raster.c'), '-o', str(raster_obj)],
        check=True, timeout=60,
    )
    objs.append(str(raster_obj))

    gl_obj = build_dir / 'gl_raster.o'
    subprocess.run(
        ['cc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', opt_flag, '-Wall', '-Wextra', '-Werror',
         '-DALVIDAA_FMTV_GL', '-DFMTV_RASTER_TEST', *extra, '-I' + str(HERE / 'fmtv'),
         '-c', str(HERE / 'fmtv/gl_raster.c'), '-o', str(gl_obj)],
        check=True, timeout=60,
    )
    objs.append(str(gl_obj))

    cpu_dir = build_dir / 'cpu_ref'
    cpu_dir.mkdir(mode=0o700, exist_ok=True)
    shutil.copy2(HERE / 'fmtv/raster.h', cpu_dir / 'raster.h')
    shutil.copy2(HERE / 'fmtv/raster.c', cpu_dir / 'raster.c')
    cpu_wrapper = cpu_dir / 'cpu_wrapper.c'
    cpu_wrapper.write_text(CPU_WRAPPER_C, encoding='utf-8')
    cpu_obj = build_dir / 'cpu_raster.o'
    subprocess.run(
        ['cc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', opt_flag, '-Wall', '-Wextra', '-Werror',
         '-DFMTV_RASTER_TEST', *extra, '-I' + str(cpu_dir), *cflags,
         '-c', str(cpu_wrapper), '-o', str(cpu_obj)],
        check=True, timeout=60,
    )
    objs.append(str(cpu_obj))

    shell_obj = build_dir / 'shell.o'
    subprocess.run(
        ['c++', '-std=c++11', '-D_POSIX_C_SOURCE=200809L', opt_flag, '-Wall', '-Wextra', '-Werror',
         *extra, *includes, *cflags, '-c', str(HERE / 'alvidaa/shell.cpp'), '-o', str(shell_obj)],
        check=True, timeout=60,
    )
    objs.append(str(shell_obj))

    harness_cpp = build_dir / 'harness.cpp'
    harness_cpp.write_text(TEST_HARNESS_CPP, encoding='utf-8')
    binary = build_dir / 'fmtv-gl-raster-tests'
    link_wrap = [
        '-Wl,--wrap=fmtv_raster_open_fd,--wrap=fmtv_raster_images,--wrap=fmtv_raster_close,--wrap=fmtv_raster_draw'
    ]
    subprocess.run(
        ['c++', '-std=c++11', '-D_POSIX_C_SOURCE=200809L', opt_flag, '-Wall', '-Wextra', '-Werror',
         '-DALVIDAA_FMTV_GL', '-DFMTV_RASTER_TEST', *extra, *includes, str(harness_cpp), *objs,
         *link_wrap, *libs, '-ldl', '-lm', '-lpthread', '-o', str(binary)],
        check=True, timeout=60,
    )
    return binary


class FmtvGlRasterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix='fmtv-gl-raster-suite-')
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.root = Path(cls.tmp.name)
        cls.build_dir = cls.root / 'build'
        cls.build_dir.mkdir(mode=0o700)
        cls.assets_dir, cls.catalog_path = generate_test_assets_and_catalog(cls.root)
        cls.binary = compile_gl_test_binary(cls.build_dir, opt_flag='-O2')

    def _run_case(self, *args, env=None, timeout=180):
        run_env = os.environ.copy()
        run_env.pop('ALVIDAA_GPU', None)
        if env:
            run_env.update(env)
        res = subprocess.run([str(self.binary), *args], capture_output=True, text=True,
                             timeout=timeout, env=run_env)
        self.assertEqual(res.returncode, 0, f'stdout:\n{res.stdout}\nstderr:\n{res.stderr}')
        self.last_stderr = res.stderr
        return res.stdout

    def assert_collector_limits(self, lines):
        # takeover.cjs keeps the frames summary up to 320 characters and every other line up to 200.
        for line in lines:
            self.assertLessEqual(len(line), 320 if ' frames=' in line else 200, line)

    def test_window_presentation_parity_no_change_skip_and_detach(self):
        img_dir = self.root / 'images-window'
        state = self.root / 'state-window'
        img_dir.mkdir(mode=0o700, exist_ok=True)
        state.mkdir(mode=0o700, exist_ok=True)
        out = self._run_case('window', str(self.assets_dir), str(img_dir), str(state), str(self.catalog_path))
        self.assertIn('window passed', out)
        lines = [line for line in self.last_stderr.splitlines() if line.startswith('fmtv-raster:')]
        self.assertTrue(any(re.fullmatch(r'fmtv-raster: gpu=active gl=\d+\.\d+ platform=0x[0-9a-f]+ present=window', line)
                            for line in lines), lines)
        self.assertEqual(sum(1 for line in lines if line.startswith('fmtv-raster: window config=')), 1, lines)
        self.assertTrue(any('swap=' in line and line.endswith(' redraw=full') for line in lines), lines)
        self.assertTrue(any(re.fullmatch(r'fmtv-raster: frames=\d+ gpu_frames=\d+ first_ms=[\d.]+ avg_ms=[\d.]+ max_ms=[\d.]+', line)
                            for line in lines), lines)
        self.assertTrue(any(re.fullmatch(r'fmtv-raster: gpu_ms start=[\d.]+ upload=[\d.]+ upload_first=[\d.]+ decode=[\d.]+ '
                                         r'record_avg=[\d.]+ submit_avg=[\d.]+ swap_avg=[\d.]+ swap_max=[\d.]+ draws_avg=[\d.]+ '
                                         r'finish=0 interval=-1 cfg=-?\d+--?\d+', line)
                            for line in lines), lines)
        # gpu=not-built lines come from the CPU reference raster the harness compares against.
        self.assertFalse(any('gpu=disabled' in line or 'gpu=failed' in line for line in lines), lines)
        self.assert_collector_limits(lines)

    def test_gpu_failures_fail_the_draw_without_cpu_pixels(self):
        expected = {'start': 'step=egl-window-surface-test', 'frame': 'step=frame-test', 'no-window': 'step=no-window'}
        for where, step in expected.items():
            with self.subTest(where=where):
                out = self._run_case('gpu_fail', str(self.assets_dir), where)
                self.assertIn(f'gpu_fail {where} passed', out)
                lines = [line for line in self.last_stderr.splitlines() if line.startswith('fmtv-raster:')]
                failed = [line for line in lines if 'gpu=failed' in line]
                self.assertEqual(len(failed), 1, lines)
                self.assertRegex(failed[0], rf'^fmtv-raster: gpu=failed {re.escape(step)} err=0x[0-9a-f]+ renderer=none$')
                self.assertFalse(any('gpu=disabled' in line or 'gpu=not-built' in line for line in lines), lines)
                self.assertEqual(any('gpu=active' in line for line in lines), where == 'frame', lines)
                self.assert_collector_limits(lines)

    def test_apps_grid_cpu_side_counts(self):
        state = self.root / 'state-counts'
        state.mkdir(mode=0o700, exist_ok=True)
        out = self._run_case('counts', str(self.assets_dir), str(state), str(self.catalog_path),
                             env={'FMTV_TEST_NO_CAPTURE': '1'})
        self.assertIn('counts passed', out)
        for label in ('first-draw', 'focus-move', 'no-change', 'reopen-first'):
            self.assertRegex(out, rf'(?m)^{label} +draws=\d+ ')
        if os.environ.get('FMTV_PRINT_COUNTS'):
            print(out)

    def test_no_egl_gles_dt_needed(self):
        if not shutil.which('readelf'):
            self.skipTest('readelf not available')
        out = subprocess.check_output(['readelf', '-d', str(self.binary)], text=True)
        self.assertNotIn('libEGL', out)
        self.assertNotIn('libGLESv2', out)

    def test_synthetic_parity_vs_cpu(self):
        img_dir = self.root / 'images-synth'
        img_dir.mkdir(mode=0o700, exist_ok=True)
        out = self._run_case('synthetic', str(self.assets_dir), str(img_dir))
        self.assertIn('synthetic_parity passed', out)

    def test_real_shell_28app_tour_parity_and_incremental_exact(self):
        state = self.root / 'state-shell'
        state.mkdir(mode=0o700, exist_ok=True)
        out = self._run_case('shell_tour', str(self.assets_dir), str(state), str(self.catalog_path), timeout=300)
        self.assertIn('shell_tour passed', out)

    def test_photo_invalidation_and_dir_swap(self):
        dir1 = self.root / 'images-inv1'
        dir2 = self.root / 'images-inv2'
        dir1.mkdir(mode=0o700, exist_ok=True)
        dir2.mkdir(mode=0o700, exist_ok=True)
        out = self._run_case('invalidation', str(self.assets_dir), str(dir1), str(dir2))
        self.assertIn('invalidation_tests passed', out)

    def test_gpu_cache_caps_and_glyph_atlas_reset(self):
        img_dir = self.root / 'images-caps'
        img_dir.mkdir(mode=0o700, exist_ok=True)
        out = self._run_case('caps', str(self.assets_dir), str(img_dir))
        self.assertIn('gpu_caps_and_atlas passed', out)

    def test_lifecycle_dual_instance_and_fault_failure(self):
        img_dir = self.root / 'images-life'
        state = self.root / 'state-life'
        img_dir.mkdir(mode=0o700, exist_ok=True)
        state.mkdir(mode=0o700, exist_ok=True)
        out = self._run_case('lifecycle', str(self.assets_dir), str(img_dir),
                             str(state), str(self.catalog_path))
        self.assertIn('lifecycle_and_failure passed', out)

    def test_alvidaa_gpu_zero_disables_gpu(self):
        img_dir = self.root / 'images-off'
        state = self.root / 'state-off'
        img_dir.mkdir(mode=0o700, exist_ok=True)
        state.mkdir(mode=0o700, exist_ok=True)
        out = self._run_case('disabled', str(self.assets_dir), str(img_dir),
                             str(state), str(self.catalog_path), env={'ALVIDAA_GPU': '0'})
        self.assertIn('gpu_disabled passed', out)
        self.assertIn('fmtv-raster: gpu=disabled renderer=cpu', self.last_stderr)
        self.assertNotIn('gpu=active', self.last_stderr)

    def test_asan_ubsan_live_egl_and_cpu_lsan(self):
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

        asan_bin = compile_gl_test_binary(
            asan_dir, opt_flag='-O1',
            extra_flags=['-fsanitize=address,undefined', '-fno-omit-frame-pointer'],
        )

        # 1. Live EGL stress with detect_leaks=0
        img_life = self.root / 'images-asan-life'
        state_life = self.root / 'state-asan-life'
        img_caps = self.root / 'images-asan-caps'
        img_life.mkdir(mode=0o700, exist_ok=True)
        state_life.mkdir(mode=0o700, exist_ok=True)
        img_caps.mkdir(mode=0o700, exist_ok=True)

        env_noleak = os.environ.copy()
        env_noleak.pop('ALVIDAA_GPU', None)
        env_noleak['ASAN_OPTIONS'] = 'detect_leaks=0'

        res_life = subprocess.run(
            [str(asan_bin), 'lifecycle', str(self.assets_dir), str(img_life),
             str(state_life), str(self.catalog_path)],
            capture_output=True, text=True, timeout=180, env=env_noleak,
        )
        self.assertEqual(res_life.returncode, 0, f'stdout:\n{res_life.stdout}\nstderr:\n{res_life.stderr}')
        self.assertIn('lifecycle_and_failure passed', res_life.stdout)

        res_caps = subprocess.run(
            [str(asan_bin), 'caps', str(self.assets_dir), str(img_caps)],
            capture_output=True, text=True, timeout=180, env=env_noleak,
        )
        self.assertEqual(res_caps.returncode, 0, f'stdout:\n{res_caps.stdout}\nstderr:\n{res_caps.stderr}')
        self.assertIn('gpu_caps_and_atlas passed', res_caps.stdout)

        # 2. ALVIDAA_GPU=0 lifecycle with full LSan (detect_leaks=1)
        img_off = self.root / 'images-asan-off'
        state_off = self.root / 'state-asan-off'
        img_off.mkdir(mode=0o700, exist_ok=True)
        state_off.mkdir(mode=0o700, exist_ok=True)

        env_lsan = os.environ.copy()
        env_lsan['ALVIDAA_GPU'] = '0'
        env_lsan['ASAN_OPTIONS'] = 'detect_leaks=1'

        res_off = subprocess.run(
            [str(asan_bin), 'disabled', str(self.assets_dir), str(img_off),
             str(state_off), str(self.catalog_path)],
            capture_output=True, text=True, timeout=180, env=env_lsan,
        )
        self.assertEqual(res_off.returncode, 0, f'stdout:\n{res_off.stdout}\nstderr:\n{res_off.stderr}')
        self.assertIn('gpu_disabled passed', res_off.stdout)


def compile_bench_binary(build_dir: Path):
    cflags, libs = pkg_config_flags()
    includes = ['-I' + str(HERE / 'emulator/include'), '-I' + str(HERE)]
    raster_obj = build_dir / 'bench_raster.o'
    gl_obj = build_dir / 'bench_gl_raster.o'
    shell_obj = build_dir / 'bench_shell.o'
    bench_cpp = build_dir / 'bench.cpp'
    bench_cpp.write_text(BENCH_CPP, encoding='utf-8')

    subprocess.run(
        ['cc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-O2', '-Wall', '-Wextra', '-Werror',
         '-DALVIDAA_FMTV_GL', '-DFMTV_RASTER_TEST', '-I' + str(HERE / 'fmtv'), *cflags,
         '-c', str(HERE / 'fmtv/raster.c'), '-o', str(raster_obj)],
        check=True, timeout=60,
    )
    subprocess.run(
        ['cc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-O2', '-Wall', '-Wextra', '-Werror',
         '-DALVIDAA_FMTV_GL', '-DFMTV_RASTER_TEST', '-I' + str(HERE / 'fmtv'),
         '-c', str(HERE / 'fmtv/gl_raster.c'), '-o', str(gl_obj)],
        check=True, timeout=60,
    )
    subprocess.run(
        ['c++', '-std=c++11', '-D_POSIX_C_SOURCE=200809L', '-O2', '-Wall', '-Wextra', '-Werror',
         *includes, *cflags, '-c', str(HERE / 'alvidaa/shell.cpp'), '-o', str(shell_obj)],
        check=True, timeout=60,
    )
    binary = build_dir / 'fmtv-gl-bench'
    subprocess.run(
        ['c++', '-std=c++11', '-D_POSIX_C_SOURCE=200809L', '-O2', '-Wall', '-Wextra', '-Werror',
         '-DALVIDAA_FMTV_GL', '-DFMTV_RASTER_TEST', *includes, str(bench_cpp), str(shell_obj), str(raster_obj), str(gl_obj),
         *libs, '-ldl', '-lm', '-lpthread', '-o', str(binary)],
        check=True, timeout=60,
    )
    return binary


def run_benchmark():
    with tempfile.TemporaryDirectory(prefix='fmtv-gl-raster-bench-') as tmp:
        root = Path(tmp)
        build_dir = root / 'build'
        build_dir.mkdir(mode=0o700)
        assets_dir, catalog_path = generate_test_assets_and_catalog(root)
        binary = compile_bench_binary(build_dir)

        def run_mode(gpu_val: str, tag: str):
            img_dir = root / f'images-{tag}'
            state_dir = root / f'state-{tag}'
            img_dir.mkdir(mode=0o700)
            state_dir.mkdir(mode=0o700)
            env = os.environ.copy()
            env['ALVIDAA_GPU'] = gpu_val
            env['FMTV_TEST_NO_CAPTURE'] = '1'  # no test read-back in the timings
            out = subprocess.check_output(
                [str(binary), str(assets_dir), str(img_dir), str(state_dir), str(catalog_path)],
                text=True, timeout=180, env=env,
            )
            return json.loads(out.strip().splitlines()[-1])

        cpu = run_mode('0', 'cpu')
        gpu = run_mode('1', 'gpu')

        rows = [
            ('Dock (cold)', 'dock_cold_ms'),
            ('Dock (warm nav avg)', 'dock_warm_ms'),
            ('Shortcuts (cold)', 'shortcuts_cold_ms'),
            ('Shortcuts (warm nav avg)', 'shortcuts_warm_ms'),
            ('Apps grid 28-app (cold)', 'apps_cold_ms'),
            ('Apps grid 28-app (warm nav avg)', 'apps_warm_ms'),
            ('Apps grid 28-app (full-screen scroll)', 'apps_scroll_ms'),
            ('Ken Burns op==5 (1920x1080 warm avg)', 'kenburns_warm_ms'),
        ]
        print('Stage 1 CPU (ALVIDAA_GPU=0) vs Stage 2 GPU (ALVIDAA_GPU=1) -O2 benchmark:')
        print(f"{'Scenario':<42} {'CPU Stage 1':>12} {'GPU Stage 2':>12} {'Speedup':>10}")
        print('-' * 80)
        for label, key in rows:
            speedup = cpu[key] / gpu[key] if gpu[key] > 0 else float('inf')
            print(f"{label:<42} {cpu[key]:>9.3f} ms {gpu[key]:>9.3f} ms {speedup:>9.2f}x")


def main():
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument('--bench', action='store_true')
    args, remaining = parser.parse_known_args()
    if args.bench:
        run_benchmark()
        return
    sys.argv = [sys.argv[0], *remaining]
    unittest.main()


if __name__ == '__main__':
    main()
