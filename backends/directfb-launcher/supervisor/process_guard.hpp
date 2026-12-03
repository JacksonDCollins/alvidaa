#pragma once

// Process identity verification, reversible bind-mount override, stock hisenseUI
// restore, boot-scoped crash-loop guard, and independent forked fallback watchdog
// for the standalone C++ DirectFB launcher supervisor.
// Replaces takeover.cjs + restore-stock.cjs + fmtv-guard.sh with zero Node deps.

#include "hex_json.hpp"
#include "sha256.hpp"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <sstream>
#include <string>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace alvidaa {
namespace supervisor {

inline uint64_t monotonic_ms() {
    struct timespec ts = {};
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return static_cast<uint64_t>(ts.tv_sec) * 1000u + static_cast<uint64_t>(ts.tv_nsec) / 1000000u;
}

inline uint64_t wall_ms() {
    struct timespec ts = {};
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) return 0;
    return static_cast<uint64_t>(ts.tv_sec) * 1000u + static_cast<uint64_t>(ts.tv_nsec) / 1000000u;
}

inline void sleep_ms(uint64_t ms) {
    struct timespec req = {};
    req.tv_sec = static_cast<time_t>(ms / 1000u);
    req.tv_nsec = static_cast<long>((ms % 1000u) * 1000000u);
    while (nanosleep(&req, &req) != 0 && errno == EINTR) {}
}

struct ProcIdentity {
    bool valid;
    pid_t pid;
    std::string start;
    std::string exe;
    uid_t uids[4];
    bool has_uids;

    ProcIdentity() : valid(false), pid(0), has_uids(false) {
        uids[0] = uids[1] = uids[2] = uids[3] = 0;
    }

    bool all_uids_equal(uid_t expected) const {
        if (!has_uids) return false;
        return uids[0] == expected && uids[1] == expected &&
               uids[2] == expected && uids[3] == expected;
    }
};

inline bool same_identity(const ProcIdentity& a, const ProcIdentity& b) {
    return a.valid && b.valid && a.pid == b.pid && a.start == b.start && a.exe == b.exe;
}

inline bool read_symlink_path(const std::string& path, std::string& out) {
    char buf[4096];
    ssize_t n = readlink(path.c_str(), buf, sizeof(buf) - 1);
    if (n <= 0) return false;
    buf[n] = '\0';
    out.assign(buf, static_cast<size_t>(n));
    return true;
}

inline ProcIdentity read_proc_identity(const std::string& proc_root, pid_t pid) {
    ProcIdentity id;
    if (pid <= 0) return id;
    std::string base = proc_root + "/" + std::to_string(static_cast<long>(pid));
    std::string stat_text;
    if (!read_proc_file(base + "/stat", stat_text, 16384)) return id;
    size_t rparen = stat_text.rfind(')');
    if (rparen == std::string::npos || rparen + 2 >= stat_text.size()) return id;
    std::istringstream ss(stat_text.substr(rparen + 2));
    std::string field;
    // After ') ', field 0 is state (stat field 3); index 19 is starttime (stat field 22).
    for (int i = 0; i <= 19; ++i) {
        if (!(ss >> field)) return id;
    }
    std::string exe;
    if (!read_symlink_path(base + "/exe", exe)) return id;

    std::string status_text;
    if (read_proc_file(base + "/status", status_text, 65536)) {
        size_t pos = status_text.find("\nUid:");
        if (pos == std::string::npos && status_text.compare(0, 4, "Uid:") == 0) pos = 0;
        else if (pos != std::string::npos) pos += 1;
        if (pos != std::string::npos) {
            size_t nl = status_text.find('\n', pos);
            std::string line = status_text.substr(pos + 4, nl == std::string::npos ? std::string::npos : nl - (pos + 4));
            std::istringstream us(line);
            unsigned long u0 = 0, u1 = 0, u2 = 0, u3 = 0;
            if (us >> u0 >> u1 >> u2 >> u3) {
                id.uids[0] = static_cast<uid_t>(u0);
                id.uids[1] = static_cast<uid_t>(u1);
                id.uids[2] = static_cast<uid_t>(u2);
                id.uids[3] = static_cast<uid_t>(u3);
                id.has_uids = true;
            }
        }
    }

    id.valid = true;
    id.pid = pid;
    id.start = field;
    id.exe = exe;
    return id;
}

inline std::vector<ProcIdentity> scan_processes_by_exe(const std::string& proc_root,
                                                       const std::string& target_exe) {
    std::vector<ProcIdentity> out;
    DIR* dir = opendir(proc_root.c_str());
    if (!dir) return out;
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        std::string name(ent->d_name);
        if (!is_decimal_digits(name, 1, 10, false)) continue;
        uint64_t p = 0;
        if (!parse_u64_strict(name, p) || p == 0) continue;
        ProcIdentity id = read_proc_identity(proc_root, static_cast<pid_t>(p));
        if (id.valid && id.exe == target_exe) out.push_back(id);
    }
    closedir(dir);
    return out;
}

inline std::vector<ProcIdentity> scan_processes_by_exes(const std::string& proc_root,
                                                        const std::vector<std::string>& target_exes) {
    std::vector<ProcIdentity> out;
    if (target_exes.empty()) return out;
    DIR* dir = opendir(proc_root.c_str());
    if (!dir) return out;
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        std::string name(ent->d_name);
        if (!is_decimal_digits(name, 1, 10, false)) continue;
        uint64_t p = 0;
        if (!parse_u64_strict(name, p) || p == 0) continue;
        ProcIdentity id = read_proc_identity(proc_root, static_cast<pid_t>(p));
        if (!id.valid) continue;
        for (size_t i = 0; i < target_exes.size(); ++i) {
            if (id.exe == target_exes[i]) {
                out.push_back(id);
                break;
            }
        }
    }
    closedir(dir);
    return out;
}

inline bool owned_kill(const std::string& proc_root, const ProcIdentity& expected, int sig) {
    if (!expected.valid) return false;
    ProcIdentity cur = read_proc_identity(proc_root, expected.pid);
    if (!same_identity(cur, expected)) return false;
    return kill(expected.pid, sig) == 0;
}

inline bool stop_owned_process(const std::string& proc_root,
                               const ProcIdentity& target,
                               uint64_t term_wait_ms = 4000,
                               uint64_t kill_wait_ms = 2000) {
    if (!target.valid) return true;
    if (!same_identity(read_proc_identity(proc_root, target.pid), target)) return true;
    owned_kill(proc_root, target, SIGTERM);
    uint64_t deadline = monotonic_ms() + term_wait_ms;
    while (monotonic_ms() < deadline) {
        if (!same_identity(read_proc_identity(proc_root, target.pid), target)) return true;
        sleep_ms(100);
    }
    owned_kill(proc_root, target, SIGKILL);
    deadline = monotonic_ms() + kill_wait_ms;
    while (monotonic_ms() < deadline) {
        if (!same_identity(read_proc_identity(proc_root, target.pid), target)) return true;
        sleep_ms(100);
    }
    return !same_identity(read_proc_identity(proc_root, target.pid), target);
}

inline uint64_t read_mem_available_kib(const std::string& meminfo_path) {
    std::string text;
    if (!read_proc_file(meminfo_path, text, 65536)) return 0;
    std::istringstream ss(text);
    std::string line;
    while (std::getline(ss, line)) {
        if (line.compare(0, 13, "MemAvailable:") == 0) {
            std::istringstream ls(line.substr(13));
            uint64_t kib = 0;
            if (ls >> kib) return kib;
        }
    }
    return 0;
}

inline std::string read_boot_id(const std::string& boot_id_path) {
    std::string text;
    if (!read_proc_file(boot_id_path, text, 1024)) return std::string();
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
        text.pop_back();
    }
    return text;
}

inline bool is_mountpoint_in_mountinfo(const std::string& mountinfo_path, const std::string& target) {
    std::string text;
    if (!read_proc_file(mountinfo_path, text, 262144)) return false;
    std::istringstream ss(text);
    std::string line;
    while (std::getline(ss, line)) {
        std::istringstream ls(line);
        std::string f0, f1, f2, f3, f4;
        if (ls >> f0 >> f1 >> f2 >> f3 >> f4) {
            if (f4 == target) return true;
        }
    }
    return false;
}

inline bool write_atomic_file(const std::string& path, const std::string& data, mode_t mode) {
    std::string tmp = path + ".tmp." + std::to_string(static_cast<long>(getpid()));
    int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, mode);
    if (fd < 0) return false;
    size_t off = 0;
    bool ok = true;
    while (off < data.size()) {
        ssize_t n = write(fd, data.data() + off, data.size() - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            ok = false;
            break;
        }
        off += static_cast<size_t>(n);
    }
    if (ok && (fchmod(fd, mode) != 0 || fsync(fd) != 0)) ok = false;
    close(fd);
    if (ok && rename(tmp.c_str(), path.c_str()) == 0) return true;
    unlink(tmp.c_str());
    return false;
}

struct GuardConfig {
    std::string proc_root;
    std::string mountinfo_path;
    std::string boot_id_path;
    std::string meminfo_path;
    std::string startgui_path;
    std::string secure_exec_path;
    std::string secure_exec_arg;
    std::string secure_exec_sha256;
    std::string hisense_ui_exe;
    std::vector<std::string> stock_ui_exes;
    std::vector<std::string> lower_exes;
    uid_t ui_uid;
    std::string runtime_dir;
    std::string boot_state_dir;
    std::string stop_file;
    std::string pid_file;
    bool require_lower_baseline;
    bool require_stock_uid311;
    bool require_ui_uid311;
    bool pin_secure_exec;
    bool check_memory_floor;
    uint64_t pre_takeover_kib;
    uint64_t runtime_mem_kib;
    uint64_t first_frame_timeout_ms;
    uint64_t heartbeat_ms;
    uint64_t catalog_refresh_ms;
    uint64_t stock_wait_before_explicit_ms;
    uint64_t stock_wait_total_ms;
    // Non-empty ONLY in offline host tests (never touches /opt or /usr/local).
    std::string sim_mount_file;

    GuardConfig()
        : proc_root("/proc"),
          mountinfo_path("/proc/self/mountinfo"),
          boot_id_path("/proc/sys/kernel/random/boot_id"),
          meminfo_path("/proc/meminfo"),
          startgui_path("/opt/hisenseUI/startgui.sh"),
          secure_exec_path("/usr/local/bin/secure_exec"),
          secure_exec_arg("hisenseUI"),
          secure_exec_sha256("56d583ec6362d1c601d9da91d684fd30ca492c229d3e710fb36931506e63d06f"),
          hisense_ui_exe("/opt/hisenseUI/bin/hisenseUI"),
          ui_uid(311),
          runtime_dir("/dev/shm"),
          boot_state_dir("/var/local/alvidaa/directfb/runtime"),
          require_lower_baseline(true),
          require_stock_uid311(true),
          require_ui_uid311(true),
          pin_secure_exec(true),
          check_memory_floor(true),
          pre_takeover_kib(65536),
          runtime_mem_kib(196608),
          first_frame_timeout_ms(20000),
          heartbeat_ms(500),
          catalog_refresh_ms(2000),
          stock_wait_before_explicit_ms(20000),
          stock_wait_total_ms(30000) {
        lower_exes.push_back("/usr/local/bin/systemserver");
        lower_exes.push_back("/usr/local/bin/tvmain");
        lower_exes.push_back("/basic/app_man");
    }

    std::vector<std::string> effective_stock_ui_exes() const {
        if (!stock_ui_exes.empty()) return stock_ui_exes;
        std::vector<std::string> one;
        if (!hisense_ui_exe.empty()) one.push_back(hisense_ui_exe);
        return one;
    }
};

struct FallbackMarker {
    bool valid;
    std::string boot_id;
    std::string reason;
    bool recovered;
    uint64_t timestamp_ms;

    FallbackMarker() : valid(false), recovered(false), timestamp_ms(0) {}
};

inline std::string fallback_marker_path(const GuardConfig& cfg) {
    return cfg.boot_state_dir + "/fallback.json";
}

inline FallbackMarker read_fallback_marker(const GuardConfig& cfg) {
    FallbackMarker out;
    std::string raw;
    if (!read_proc_file(fallback_marker_path(cfg), raw, 16384)) return out;
    picojson::value v;
    if (!parse_json(raw, v) || !v.is<picojson::object>()) return out;
    const picojson::object& o = v.get<picojson::object>();
    if (!json_string(o, "bootId", out.boot_id) || out.boot_id.empty()) return out;
    json_string(o, "reason", out.reason);
    json_bool(o, "recovered", out.recovered);
    picojson::object::const_iterator ts_it = o.find("timestampMs");
    if (ts_it != o.end() && ts_it->second.is<double>()) {
        out.timestamp_ms = static_cast<uint64_t>(ts_it->second.get<double>());
    }
    out.valid = true;
    return out;
}

inline bool write_fallback_marker(const GuardConfig& cfg,
                                  const std::string& boot_id,
                                  const std::string& reason,
                                  bool recovered) {
    if (cfg.boot_state_dir.empty()) return false;
    mkdir(cfg.boot_state_dir.c_str(), 0700);
    picojson::object o;
    o["bootId"] = picojson::value(boot_id);
    o["reason"] = picojson::value(reason);
    o["recovered"] = picojson::value(recovered);
    o["timestampMs"] = picojson::value(double(wall_ms()));
    return write_atomic_file(fallback_marker_path(cfg), picojson::value(o).serialize() + "\n", 0600);
}

inline bool is_override_mounted(const GuardConfig& cfg) {
    if (!cfg.sim_mount_file.empty()) {
        struct stat st = {};
        return lstat(cfg.sim_mount_file.c_str(), &st) == 0;
    }
    return is_mountpoint_in_mountinfo(cfg.mountinfo_path, cfg.startgui_path);
}

inline bool mount_startgui_override(const GuardConfig& cfg,
                                    const std::string& override_path,
                                    std::string& err) {
    if (is_override_mounted(cfg)) {
        err = "existing startgui override";
        return false;
    }
    if (!cfg.sim_mount_file.empty()) {
        // Offline host test simulation: refuse if target looks like a real TV system path.
        if (cfg.startgui_path.compare(0, 5, "/opt/") == 0 ||
            cfg.startgui_path.compare(0, 11, "/usr/local/") == 0) {
            err = "sim-mount refused on system path";
            return false;
        }
        if (!write_atomic_file(cfg.sim_mount_file, override_path + "\n", 0600)) {
            err = "sim-mount write failed";
            return false;
        }
        return true;
    }
    if (mount(override_path.c_str(), cfg.startgui_path.c_str(), nullptr, MS_BIND, nullptr) != 0) {
        err = std::string("mount --bind failed: ") + std::strerror(errno);
        return false;
    }
    struct stat a = {}, b = {};
    if (stat(override_path.c_str(), &a) != 0 || stat(cfg.startgui_path.c_str(), &b) != 0 ||
        a.st_dev != b.st_dev || a.st_ino != b.st_ino) {
        umount2(cfg.startgui_path.c_str(), 0);
        err = "override not mounted";
        return false;
    }
    return true;
}

inline bool unmount_startgui_override(const GuardConfig& cfg,
                                      const std::string& override_path,
                                      const std::string& expected_original_hash,
                                      std::string& err) {
    if (!cfg.sim_mount_file.empty()) {
        std::string content;
        if (read_proc_file(cfg.sim_mount_file, content, 4096)) {
            while (!content.empty() && (content.back() == '\n' || content.back() == '\r')) content.pop_back();
            if (!override_path.empty() && content != override_path) {
                err = "unowned sim launch override";
                return false;
            }
            unlink(cfg.sim_mount_file.c_str());
        }
    } else if (is_mountpoint_in_mountinfo(cfg.mountinfo_path, cfg.startgui_path)) {
        if (!override_path.empty()) {
            struct stat a = {}, b = {};
            if (stat(override_path.c_str(), &a) != 0 || stat(cfg.startgui_path.c_str(), &b) != 0 ||
                a.st_dev != b.st_dev || a.st_ino != b.st_ino) {
                err = "unowned launch override";
                return false;
            }
        }
        if (umount2(cfg.startgui_path.c_str(), 0) != 0) {
            if (is_mountpoint_in_mountinfo(cfg.mountinfo_path, cfg.startgui_path)) {
                err = std::string("umount failed: ") + std::strerror(errno);
                return false;
            }
        }
    }
    if (is_override_mounted(cfg)) {
        err = "override still mounted";
        return false;
    }
    if (!expected_original_hash.empty()) {
        std::string current_hash;
        if (!sha256_file(cfg.startgui_path, current_hash, 1024u * 1024u) ||
            current_hash != expected_original_hash) {
            err = "original launch script hash mismatch after unmount";
            return false;
        }
    }
    return true;
}

struct RestorePlan {
    std::string override_path;
    std::string original_hash;
    std::string boot_id;
    std::string restart_claim_path;
    std::vector<ProcIdentity> lower;
    ProcIdentity ui_child;
};

struct RestoreResult {
    bool ok;
    bool override_removed;
    bool explicit_stock_launch;
    bool lower_unchanged;
    bool same_boot;
    pid_t stock_pid;
    std::string error;

    RestoreResult()
        : ok(false),
          override_removed(false),
          explicit_stock_launch(false),
          lower_unchanged(true),
          same_boot(true),
          stock_pid(0) {}

    std::string to_json() const {
        picojson::object o;
        o["ok"] = picojson::value(ok);
        o["overrideRemoved"] = picojson::value(override_removed);
        o["explicitStockLaunch"] = picojson::value(explicit_stock_launch);
        o["lowerUnchanged"] = picojson::value(lower_unchanged);
        o["sameBoot"] = picojson::value(same_boot);
        if (stock_pid > 0) o["stockPid"] = picojson::value(double(stock_pid));
        if (!error.empty()) o["error"] = picojson::value(error);
        return picojson::value(o).serialize();
    }
};

inline bool check_lower_unchanged(const GuardConfig& cfg, const std::vector<ProcIdentity>& lower) {
    if (!cfg.require_lower_baseline) return true;
    for (size_t i = 0; i < lower.size(); ++i) {
        if (!same_identity(read_proc_identity(cfg.proc_root, lower[i].pid), lower[i])) {
            return false;
        }
    }
    return true;
}

// Bounded, idempotent stock restoration (C++ port of restore-stock.cjs).
// Never runs power/reset commands and never spawns a competing GUI.
inline RestoreResult restore_stock_gui(const GuardConfig& cfg, const RestorePlan& plan) {
    RestoreResult res;
    if (plan.ui_child.valid) {
        if (!stop_owned_process(cfg.proc_root, plan.ui_child, 4000, 2000)) {
            res.error = "replacement UI still alive";
            return res;
        }
    }

    std::string umount_err;
    if (!unmount_startgui_override(cfg, plan.override_path, plan.original_hash, umount_err)) {
        res.error = umount_err;
        return res;
    }
    res.override_removed = true;

    bool launched = false;
    uint64_t start_ms = monotonic_ms();
    uint64_t explicit_at = start_ms + cfg.stock_wait_before_explicit_ms;
    uint64_t deadline = start_ms + cfg.stock_wait_total_ms;

    for (;;) {
        std::vector<ProcIdentity> guis = scan_processes_by_exes(cfg.proc_root, cfg.effective_stock_ui_exes());
        if (guis.size() > 1) {
            res.error = "multiple stock GUI processes";
            return res;
        }
        if (guis.size() == 1) {
            if (cfg.require_stock_uid311 && !guis[0].all_uids_equal(cfg.ui_uid)) {
                res.error = "unexpected stock GUI credentials";
                return res;
            }
            res.lower_unchanged = check_lower_unchanged(cfg, plan.lower);
            res.same_boot = plan.boot_id.empty() || (read_boot_id(cfg.boot_id_path) == plan.boot_id);
            if (!res.lower_unchanged || !res.same_boot) {
                res.error = "lower services or boot changed";
                return res;
            }
            res.ok = true;
            res.stock_pid = guis[0].pid;
            res.explicit_stock_launch = launched;
            return res;
        }

        uint64_t now = monotonic_ms();
        if (!launched && now >= explicit_at && !plan.restart_claim_path.empty()) {
            if (cfg.pin_secure_exec) {
                std::string se_hash;
                if (!sha256_file(cfg.secure_exec_path, se_hash, 8u * 1024u * 1024u) ||
                    se_hash != cfg.secure_exec_sha256) {
                    res.error = "secure_exec pin changed";
                    return res;
                }
            }
            if (!check_lower_unchanged(cfg, plan.lower) ||
                (!plan.boot_id.empty() && read_boot_id(cfg.boot_id_path) != plan.boot_id)) {
                res.error = "baseline changed before stock launch";
                return res;
            }
            // Single-attempt claim shared with independent watchdog.
            int claim_fd = open(plan.restart_claim_path.c_str(),
                                O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
            if (claim_fd >= 0) {
                const char msg[] = "claimed\n";
                ssize_t unused = write(claim_fd, msg, sizeof(msg) - 1);
                (void)unused;
                close(claim_fd);
                launched = true;
                pid_t p = fork();
                if (p == 0) {
                    setsid();
                    int devnull = open("/dev/null", O_RDWR);
                    if (devnull >= 0) {
                        dup2(devnull, 0);
                        dup2(devnull, 1);
                        dup2(devnull, 2);
                        if (devnull > 2) close(devnull);
                    }
                    // Extract directory of startgui_path as cwd (e.g. /opt/hisenseUI)
                    size_t slash = cfg.startgui_path.rfind('/');
                    if (slash != std::string::npos && slash > 0) {
                        std::string dir = cfg.startgui_path.substr(0, slash);
                        int rc = chdir(dir.c_str());
                        (void)rc;
                    }
                    const std::string& arg1 = cfg.secure_exec_arg.empty() ? std::string("hisenseUI") : cfg.secure_exec_arg;
                    char* const argv[] = {
                        const_cast<char*>(cfg.secure_exec_path.c_str()),
                        const_cast<char*>(arg1.c_str()),
                        const_cast<char*>(cfg.startgui_path.c_str()),
                        nullptr
                    };
                    execv(cfg.secure_exec_path.c_str(), argv);
                    _exit(127);
                }
            } else if (errno != EEXIST) {
                res.error = std::string("restart claim failed: ") + std::strerror(errno);
                return res;
            }
        }

        if (now >= deadline) {
            res.error = "launch override removed, but stock GUI restoration deadline expired; no reset attempted";
            return res;
        }
        sleep_ms(100);
    }
}

}  // namespace supervisor
}  // namespace alvidaa
