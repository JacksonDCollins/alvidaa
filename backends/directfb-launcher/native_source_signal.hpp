// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <string>

namespace native_source {

// Debounces physical-input signal loss and drives burn-in-safe card drift.
// Matches stock live-tv timing: 2 s before showing "No signal", 5 s per
// position step, and immediate hide as soon as signal returns.
struct SignalTracker {
    static constexpr uint64_t kDelayMs = 2000;
    static constexpr uint64_t kDriftMs = 5000;
    static constexpr uint64_t kPollMs = 500;

    std::string input;
    std::string label;
    bool active = false;
    bool has_signal = true;
    bool shown = false;
    uint64_t no_signal_since_ms = 0;
    uint64_t shown_since_ms = 0;
    uint64_t last_poll_ms = 0;
    unsigned drift_step = 0;

    void reset() { *this = SignalTracker(); }

    void activate(const std::string& id) {
        if (active && input == id) return;
        reset();
        active = !id.empty();
        input = id;
    }

    bool due_for_poll(uint64_t now_ms) const {
        if (!active) return false;
        if (last_poll_ms == 0) return true;
        return now_ms >= last_poll_ms && now_ms - last_poll_ms >= kPollMs;
    }

    bool observe(uint64_t now_ms, bool read_ok, bool signal_present, const std::string& display_label) {
        if (!active) return false;
        last_poll_ms = now_ms;
        if (!read_ok) return false; // Fail closed: never show or flicker on transient RPC error.
        bool changed = false;
        if (!display_label.empty() && display_label != label) {
            label = display_label;
            if (shown) changed = true;
        }
        if (signal_present) {
            has_signal = true;
            no_signal_since_ms = 0;
            if (shown) {
                shown = false;
                shown_since_ms = 0;
                drift_step = 0;
                return true;
            }
            return false;
        }
        has_signal = false;
        if (no_signal_since_ms == 0) no_signal_since_ms = now_ms;
        return tick(now_ms) || changed;
    }

    bool tick(uint64_t now_ms) {
        if (!active || has_signal || no_signal_since_ms == 0) return false;
        if (!shown) {
            if (now_ms >= no_signal_since_ms && now_ms - no_signal_since_ms >= kDelayMs) {
                shown = true;
                shown_since_ms = now_ms;
                drift_step = 0;
                return true;
            }
            return false;
        }
        const uint64_t elapsed = now_ms >= shown_since_ms ? now_ms - shown_since_ms : 0;
        const unsigned step = unsigned(elapsed / kDriftMs);
        if (step != drift_step) {
            drift_step = step;
            return true;
        }
        return false;
    }
};

} // namespace native_source
