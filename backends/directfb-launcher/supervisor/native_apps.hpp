#pragma once

// Sideloaded native ARMv7 app manifest loader, catalog scanner, and direct-exec
// lifecycle runner for alvidaa-supervisor (Lane 4).
//
// Each native app lives under <appsDir>/<id>/ with a strict app.json manifest
// (schema 1) and appears in the Lane 4 catalog as tile ID "native_<id>".
// When selected, alvidaa-ui releases DirectFB/EGL completely via NativeSession,
// the supervisor executes the binary directly (defaulting to uiUid with
// dynamically probed graphics/audio/input groups, or opt-in root), watches for
// the remote Home key kill-switch (SIGTERM -> SIGKILL to -pgid), and sends
// "native-app-return <gen> <route>" once the process exits so Lane 4 resumes.

#include "app_profile.hpp"
#include "hex_json.hpp"
#include "process_guard.hpp"

#include <algorithm>
#include <cerrno>
#include <climits>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <functional>
#include <grp.h>
#include <map>
#include <sstream>
#include <string>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace alvidaa {
namespace supervisor {

static const char kNativeAppPrefix[] = "native_";
static const size_t kNativeAppPrefixLen = 7;
static const size_t kMaxNativeApps = 64;
static const size_t kMaxNativeAppArgs = 32;
static const size_t kMaxNativeAppLibPaths = 8;
static const size_t kMaxNativeAppEnv = 32;
static const size_t kMaxNativeIconBytes = 524288;

inline bool is_valid_fra_icon_bytes(const std::string& raw) {
    if (raw.size() < 12 || raw.size() > kMaxNativeIconBytes) return false;
    const bool is_fra1 = (raw.compare(0, 4, "FRA1") == 0);
    const bool is_fra2 = (raw.compare(0, 4, "FRA2") == 0);
    if (!is_fra1 && !is_fra2) return false;
    const unsigned char* b = reinterpret_cast<const unsigned char*>(raw.data());
    uint32_t w = uint32_t(b[4]) | (uint32_t(b[5]) << 8) | (uint32_t(b[6]) << 16) | (uint32_t(b[7]) << 24);
    uint32_t h = uint32_t(b[8]) | (uint32_t(b[9]) << 8) | (uint32_t(b[10]) << 16) | (uint32_t(b[11]) << 24);
    if (w == 0 || h == 0 || w > 512 || h > 512) return false;
    if (is_fra1) {
        return raw.size() == 12u + size_t(w) * size_t(h) * 4u;
    }
    return raw.size() > 12u;
}

inline bool is_valid_native_app_id(const std::string& id) {
    if (id.empty() || id.size() > 48) return false;
    char c0 = id[0];
    if (!((c0 >= 'a' && c0 <= 'z') || (c0 >= '0' && c0 <= '9'))) return false;
    for (size_t i = 1; i < id.size(); ++i) {
        char c = id[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

inline bool is_native_app_route(const std::string& route) {
    if (route.size() <= kNativeAppPrefixLen ||
        route.compare(0, kNativeAppPrefixLen, kNativeAppPrefix) != 0) {
        return false;
    }
    return is_valid_native_app_id(route.substr(kNativeAppPrefixLen));
}

inline std::string native_app_id_from_route(const std::string& route) {
    if (!is_native_app_route(route)) return "";
    return route.substr(kNativeAppPrefixLen);
}

inline bool is_safe_native_rel_path(const std::string& rel, size_t max_len = 160) {
    if (rel.empty() || rel.size() > max_len || rel[0] == '/') return false;
    for (size_t i = 0; i < rel.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(rel[i]);
        if (c < 0x20u || c > 0x7eu || c == '\\') return false;
    }
    size_t pos = 0;
    while (pos <= rel.size()) {
        size_t slash = rel.find('/', pos);
        std::string seg = (slash == std::string::npos) ? rel.substr(pos) : rel.substr(pos, slash - pos);
        if (seg.empty() || seg == "..") return false;
        if (slash == std::string::npos) break;
        pos = slash + 1;
    }
    return true;
}

inline bool is_safe_native_env_kv(const std::string& key, const std::string& val) {
    if (key.empty() || key.size() > 64 || val.size() > 192) return false;
    if (key[0] >= '0' && key[0] <= '9') return false;
    for (size_t i = 0; i < key.size(); ++i) {
        char c = key[i];
        bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    if (key.compare(0, 3, "LD_") == 0 || key.compare(0, 8, "ALVIDAA_") == 0 ||
        key == "PATH" || key == "HOME" || key == "PWD" || key == "DB_HOME" || key == "IFS" ||
        key == "ENV" || key == "BASH_ENV" || key == "SHELL" || key == "TMPDIR" ||
        key == "GCONV_PATH" || key == "HOSTALIASES" || key == "LOCPATH" ||
        key == "MALLOC_TRACE" || key == "NLSPATH" || key == "RESOLV_HOST_CONF") {
        return false;
    }
    for (size_t i = 0; i < val.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(val[i]);
        if (c < 0x20u || c > 0x7eu) return false;
    }
    return true;
}

struct NativeAppManifest {
    bool valid;
    std::string id;
    std::string tile_id;
    std::string name;
    std::string app_dir;        // Resolved canonical directory on disk
    std::string exec_rel;       // Relative path from app.json
    std::string exec_abs;       // Resolved canonical executable path inside app_dir
    std::vector<std::string> args;
    std::vector<std::string> library_paths;  // Resolved canonical dirs inside app_dir
    std::map<std::string, std::string> env;
    std::string run_as;         // "ui" (default) | "root"
    std::string home_key;       // "sigterm" (default) | "ignore"
    std::string icon_rel;       // Optional relative path from app.json
    std::string icon_abs;       // Resolved canonical FRA1/FRA2 .rgba icon inside app_dir (optional)

    NativeAppManifest() : valid(false), run_as("ui"), home_key("sigterm") {}
};

inline bool path_within_dir(const std::string& path, const std::string& dir, bool allow_equal) {
    if (dir.empty() || path.empty()) return false;
    if (allow_equal && path == dir) return true;
    const std::string prefix = (dir == "/") ? "/" : (dir + "/");
    return path.size() > prefix.size() && path.compare(0, prefix.size(), prefix) == 0;
}

// Resolve a path inside a verified directory without allowing symlink escapes.
inline bool resolve_real_path_checked(const std::string& path,
                                      uid_t trusted_uid,
                                      bool enforce_ownership,
                                      std::string& real_out,
                                      std::string& err) {
    if (enforce_ownership) {
        return resolve_trusted_path(path, trusted_uid, real_out, err);
    }
    char buf[PATH_MAX];
    if (!realpath(path.c_str(), buf)) {
        err = "cannot resolve path";
        return false;
    }
    real_out = buf;
    return true;
}

inline bool load_native_app_manifest(const std::string& apps_dir,
                                     const std::string& expected_id,
                                     uid_t trusted_uid,
                                     bool enforce_ownership,
                                     NativeAppManifest& out,
                                     std::string& err) {
    out = NativeAppManifest();
    err.clear();
    if (apps_dir.empty() || !is_valid_native_app_id(expected_id)) {
        err = "invalid app id or appsDir";
        return false;
    }

    std::string real_apps_dir;
    if (!resolve_real_path_checked(apps_dir, trusted_uid, enforce_ownership, real_apps_dir, err)) {
        return false;
    }
    struct stat apps_st = {};
    if (lstat(real_apps_dir.c_str(), &apps_st) != 0 || !S_ISDIR(apps_st.st_mode) ||
        (apps_st.st_mode & 0002) != 0 ||
        (enforce_ownership && apps_st.st_uid != trusted_uid)) {
        err = "untrusted appsDir";
        return false;
    }

    const std::string candidate_dir = real_apps_dir + "/" + expected_id;
    struct stat dir_st = {};
    if (lstat(candidate_dir.c_str(), &dir_st) != 0 || !S_ISDIR(dir_st.st_mode) ||
        (dir_st.st_mode & 0002) != 0 ||
        (enforce_ownership && dir_st.st_uid != trusted_uid)) {
        err = "untrusted app directory";
        return false;
    }

    std::string real_app_dir;
    if (!resolve_real_path_checked(candidate_dir, trusted_uid, enforce_ownership, real_app_dir, err) ||
        !path_within_dir(real_app_dir, real_apps_dir, false)) {
        if (err.empty()) err = "app directory escapes appsDir";
        return false;
    }

    FileReadPolicy policy;
    policy.max_bytes = 65536;
    policy.check_uid = enforce_ownership;
    policy.uid = trusted_uid;
    policy.check_nlink_one = true;
    policy.forbidden_mode_bits = 0002;
    policy.require_utf8 = true;

    std::string raw;
    if (!read_file_checked(real_app_dir + "/app.json", policy, raw)) {
        err = "cannot read trusted app.json";
        return false;
    }

    picojson::value root;
    if (!parse_json(raw, root) || !root.is<picojson::object>()) {
        err = "malformed app.json";
        return false;
    }
    const picojson::object& o = root.get<picojson::object>();

    uint32_t schema = 0;
    if (!json_uint32(o, "schema", schema) || schema != 1) {
        err = "unsupported app.json schema";
        return false;
    }

    NativeAppManifest m;
    if (!json_string(o, "id", m.id) || m.id != expected_id) {
        err = "app.json id mismatch";
        return false;
    }
    m.tile_id = std::string(kNativeAppPrefix) + m.id;
    m.app_dir = real_app_dir;

    if (!json_string(o, "name", m.name) || !is_valid_app_label(m.name)) {
        err = "invalid app name";
        return false;
    }

    if (!json_string(o, "exec", m.exec_rel) || !is_safe_native_rel_path(m.exec_rel)) {
        err = "invalid exec path";
        return false;
    }
    const std::string exec_candidate = real_app_dir + "/" + m.exec_rel;
    struct stat exec_lst = {};
    if (lstat(exec_candidate.c_str(), &exec_lst) != 0 || !S_ISREG(exec_lst.st_mode) ||
        (exec_lst.st_mode & 0002) != 0 || (exec_lst.st_mode & 0111) == 0 ||
        (enforce_ownership && exec_lst.st_uid != trusted_uid)) {
        err = "exec missing, non-executable, or untrusted";
        return false;
    }
    if (!resolve_real_path_checked(exec_candidate, trusted_uid, enforce_ownership, m.exec_abs, err) ||
        !path_within_dir(m.exec_abs, real_app_dir, false)) {
        if (err.empty()) err = "exec escapes app directory";
        return false;
    }

    picojson::object::const_iterator args_it = o.find("args");
    if (args_it != o.end()) {
        if (!args_it->second.is<picojson::array>()) {
            err = "args must be array";
            return false;
        }
        const picojson::array& arr = args_it->second.get<picojson::array>();
        if (arr.size() > kMaxNativeAppArgs) {
            err = "too many args";
            return false;
        }
        for (size_t i = 0; i < arr.size(); ++i) {
            if (!arr[i].is<std::string>()) {
                err = "arg must be string";
                return false;
            }
            const std::string& s = arr[i].get<std::string>();
            if (s.size() > 256 || !is_valid_utf8(s) || s.find('\0') != std::string::npos) {
                err = "invalid arg value";
                return false;
            }
            m.args.push_back(s);
        }
    }

    picojson::object::const_iterator libs_it = o.find("libraryPaths");
    if (libs_it != o.end()) {
        if (!libs_it->second.is<picojson::array>()) {
            err = "libraryPaths must be array";
            return false;
        }
        const picojson::array& arr = libs_it->second.get<picojson::array>();
        if (arr.size() > kMaxNativeAppLibPaths) {
            err = "too many libraryPaths";
            return false;
        }
        for (size_t i = 0; i < arr.size(); ++i) {
            if (!arr[i].is<std::string>()) {
                err = "libraryPaths entry must be string";
                return false;
            }
            const std::string& rel = arr[i].get<std::string>();
            if (rel != "." && !is_safe_native_rel_path(rel)) {
                err = "invalid libraryPaths entry";
                return false;
            }
            const std::string cand = (rel == ".") ? real_app_dir : (real_app_dir + "/" + rel);
            struct stat lst = {};
            std::string real_lib;
            if (lstat(cand.c_str(), &lst) != 0 || !S_ISDIR(lst.st_mode) ||
                (lst.st_mode & 0002) != 0 ||
                (enforce_ownership && lst.st_uid != trusted_uid) ||
                !resolve_real_path_checked(cand, trusted_uid, enforce_ownership, real_lib, err) ||
                !path_within_dir(real_lib, real_app_dir, true)) {
                err = "untrusted libraryPaths directory";
                return false;
            }
            m.library_paths.push_back(real_lib);
        }
    }

    picojson::object::const_iterator env_it = o.find("env");
    if (env_it != o.end()) {
        if (!env_it->second.is<picojson::object>()) {
            err = "env must be object";
            return false;
        }
        const picojson::object& eobj = env_it->second.get<picojson::object>();
        if (eobj.size() > kMaxNativeAppEnv) {
            err = "too many env entries";
            return false;
        }
        for (picojson::object::const_iterator it = eobj.begin(); it != eobj.end(); ++it) {
            if (!it->second.is<std::string>() ||
                !is_safe_native_env_kv(it->first, it->second.get<std::string>())) {
                err = "disallowed or invalid env entry";
                return false;
            }
            m.env[it->first] = it->second.get<std::string>();
        }
    }

    picojson::object::const_iterator run_it = o.find("runAs");
    if (run_it != o.end()) {
        if (!run_it->second.is<std::string>()) {
            err = "runAs must be string";
            return false;
        }
        m.run_as = run_it->second.get<std::string>();
        if (m.run_as != "ui" && m.run_as != "root") {
            err = "runAs must be ui or root";
            return false;
        }
    }

    picojson::object::const_iterator hk_it = o.find("homeKey");
    if (hk_it != o.end()) {
        if (!hk_it->second.is<std::string>()) {
            err = "homeKey must be string";
            return false;
        }
        m.home_key = hk_it->second.get<std::string>();
        if (m.home_key != "sigterm" && m.home_key != "ignore") {
            err = "homeKey must be sigterm or ignore";
            return false;
        }
    }

    picojson::object::const_iterator icon_it = o.find("icon");
    if (icon_it != o.end()) {
        if (!icon_it->second.is<std::string>() ||
            !is_safe_native_rel_path(icon_it->second.get<std::string>())) {
            err = "invalid icon path";
            return false;
        }
        m.icon_rel = icon_it->second.get<std::string>();
    }

    auto try_icon = [&](const std::string& rel) -> bool {
        if (rel.empty()) return false;
        const std::string cand = real_app_dir + "/" + rel;
        struct stat lst = {};
        if (lstat(cand.c_str(), &lst) != 0 || !S_ISREG(lst.st_mode) ||
            lst.st_nlink != 1 || (lst.st_mode & 0002) != 0 ||
            lst.st_size < 12 || static_cast<size_t>(lst.st_size) > kMaxNativeIconBytes ||
            (enforce_ownership && lst.st_uid != trusted_uid)) {
            return false;
        }
        std::string real_icon, ierr;
        if (!resolve_real_path_checked(cand, trusted_uid, enforce_ownership, real_icon, ierr) ||
            !path_within_dir(real_icon, real_app_dir, false)) {
            return false;
        }
        FileReadPolicy ip;
        ip.max_bytes = kMaxNativeIconBytes;
        ip.check_uid = enforce_ownership;
        ip.uid = trusted_uid;
        ip.check_nlink_one = true;
        ip.forbidden_mode_bits = 0002;
        ip.require_utf8 = false;
        std::string ibytes;
        if (!read_file_checked(real_icon, ip, ibytes) || !is_valid_fra_icon_bytes(ibytes)) {
            return false;
        }
        m.icon_abs = real_icon;
        return true;
    };
    if (!try_icon(m.icon_rel)) {
        try_icon("icon.rgba");
    }

    m.valid = true;
    out = m;
    return true;
}

inline size_t scan_native_apps(const std::string& apps_dir,
                               uid_t trusted_uid,
                               bool enforce_ownership,
                               std::vector<NativeAppManifest>& out,
                               size_t* refused_out = nullptr) {
    out.clear();
    size_t refused = 0;
    if (refused_out) *refused_out = 0;
    if (apps_dir.empty()) return 0;

    struct stat root_st = {};
    if (lstat(apps_dir.c_str(), &root_st) != 0) {
        return 0;
    }
    if (!S_ISDIR(root_st.st_mode) || (root_st.st_mode & 0002) != 0 ||
        (enforce_ownership && root_st.st_uid != trusted_uid)) {
        if (refused_out) *refused_out = 1;
        return 0;
    }

    DIR* dir = opendir(apps_dir.c_str());
    if (!dir) return 0;

    std::vector<std::string> names;
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        std::string name(ent->d_name);
        if (name.empty() || name[0] == '.') continue;
        names.push_back(name);
    }
    closedir(dir);

    std::sort(names.begin(), names.end());
    for (size_t i = 0; i < names.size() && out.size() < kMaxNativeApps; ++i) {
        const std::string& id = names[i];
        if (!is_valid_native_app_id(id)) {
            ++refused;
            continue;
        }
        NativeAppManifest m;
        std::string err;
        if (load_native_app_manifest(apps_dir, id, trusted_uid, enforce_ownership, m, err)) {
            out.push_back(m);
        } else {
            ++refused;
        }
    }
    if (refused_out) *refused_out = refused;
    return out.size();
}

inline bool remove_dir_contents_at(int dir_fd, int depth, size_t& removed_count, std::string& err) {
    if (depth > 16) {
        err = "directory too deep";
        return false;
    }
    int dup_fd = dup(dir_fd);
    if (dup_fd < 0) {
        err = std::strerror(errno);
        return false;
    }
    DIR* dir = fdopendir(dup_fd);
    if (!dir) {
        int e = errno;
        close(dup_fd);
        err = std::strerror(e);
        return false;
    }
    std::vector<std::string> entries;
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        std::string name(ent->d_name);
        if (name == "." || name == "..") continue;
        entries.push_back(name);
        if (removed_count + entries.size() > 4096) {
            closedir(dir);
            err = "too many entries";
            return false;
        }
    }
    closedir(dir);

    for (size_t i = 0; i < entries.size(); ++i) {
        const std::string& name = entries[i];
        struct stat st = {};
        if (fstatat(dir_fd, name.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
            if (errno == ENOENT) continue;
            err = std::strerror(errno);
            return false;
        }
        ++removed_count;
        if (S_ISDIR(st.st_mode)) {
            int sub_fd = openat(dir_fd, name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (sub_fd < 0) {
                err = std::strerror(errno);
                return false;
            }
            bool ok = remove_dir_contents_at(sub_fd, depth + 1, removed_count, err);
            close(sub_fd);
            if (!ok) return false;
            if (unlinkat(dir_fd, name.c_str(), AT_REMOVEDIR) != 0) {
                err = std::strerror(errno);
                return false;
            }
        } else {
            if (unlinkat(dir_fd, name.c_str(), 0) != 0 && errno != ENOENT) {
                err = std::strerror(errno);
                return false;
            }
        }
    }
    return true;
}

inline bool remove_native_app_dir(const std::string& apps_dir,
                                  const std::string& id,
                                  uid_t trusted_uid,
                                  bool enforce_ownership,
                                  std::string& err) {
    err.clear();
    if (apps_dir.empty() || !is_valid_native_app_id(id)) {
        err = "invalid app id or appsDir";
        return false;
    }
    std::string real_apps_dir;
    if (!resolve_real_path_checked(apps_dir, trusted_uid, enforce_ownership, real_apps_dir, err)) {
        return false;
    }
    int apps_fd = open(real_apps_dir.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (apps_fd < 0) {
        err = std::strerror(errno);
        return false;
    }
    struct stat apps_st = {};
    if (fstat(apps_fd, &apps_st) != 0 || !S_ISDIR(apps_st.st_mode) ||
        (apps_st.st_mode & 0002) != 0 ||
        (enforce_ownership && apps_st.st_uid != trusted_uid)) {
        close(apps_fd);
        err = "untrusted appsDir";
        return false;
    }

    int app_fd = openat(apps_fd, id.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (app_fd < 0) {
        int e = errno;
        close(apps_fd);
        err = (e == ENOENT) ? "app not found" : std::strerror(e);
        return false;
    }
    struct stat app_st = {};
    if (fstat(app_fd, &app_st) != 0 || !S_ISDIR(app_st.st_mode) ||
        (app_st.st_mode & 0002) != 0 ||
        (enforce_ownership && app_st.st_uid != trusted_uid)) {
        close(app_fd);
        close(apps_fd);
        err = "untrusted app directory";
        return false;
    }

    size_t removed_count = 0;
    bool ok = remove_dir_contents_at(app_fd, 0, removed_count, err);
    close(app_fd);
    if (ok && unlinkat(apps_fd, id.c_str(), AT_REMOVEDIR) != 0) {
        err = std::strerror(errno);
        ok = false;
    }
    close(apps_fd);
    return ok;
}

inline std::string sanitize_log_line(const std::string& raw, size_t max_chars = 112) {
    std::string out;
    out.reserve(std::min(raw.size(), max_chars));
    for (size_t i = 0; i < raw.size() && out.size() < max_chars; ) {
        unsigned char c = static_cast<unsigned char>(raw[i]);
        // Strip ANSI CSI sequences (\x1b[...<final>)
        if (c == 0x1b && i + 1 < raw.size() && raw[i + 1] == '[') {
            i += 2;
            while (i < raw.size()) {
                unsigned char t = static_cast<unsigned char>(raw[i++]);
                if (t >= 0x40 && t <= 0x7e) break;
            }
            continue;
        }
        ++i;
        if (c == '\t') {
            out += "  ";
            if (out.size() > max_chars) out.resize(max_chars);
        } else if (c >= 0x20 && c <= 0x7e) {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

inline bool read_native_app_log_tail(const std::string& runtime_dir,
                                     const std::string& id,
                                     std::vector<std::string>& out_lines,
                                     bool& out_exists,
                                     std::string& err,
                                     size_t max_bytes = 4096,
                                     size_t max_lines = 24) {
    out_lines.clear();
    out_exists = false;
    err.clear();
    if (runtime_dir.empty() || !is_valid_native_app_id(id)) {
        err = "invalid app id or runtimeDir";
        return false;
    }
    int dir_fd = open(runtime_dir.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dir_fd < 0) {
        if (errno == ENOENT) return true;
        err = std::strerror(errno);
        return false;
    }
    const std::string filename = "app-" + id + ".log";
    int fd = openat(dir_fd, filename.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    close(dir_fd);
    if (fd < 0) {
        if (errno == ENOENT) return true;
        err = std::strerror(errno);
        return false;
    }
    struct stat st = {};
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_nlink != 1) {
        close(fd);
        err = "unsafe log file";
        return false;
    }
    bool truncated = false;
    if (st.st_size > static_cast<off_t>(max_bytes)) {
        if (lseek(fd, st.st_size - static_cast<off_t>(max_bytes), SEEK_SET) < 0) {
            close(fd);
            err = std::strerror(errno);
            return false;
        }
        truncated = true;
    }
    std::string raw;
    char buf[1024];
    while (raw.size() < max_bytes) {
        size_t want = std::min(sizeof(buf), max_bytes - raw.size());
        ssize_t n = read(fd, buf, want);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        raw.append(buf, static_cast<size_t>(n));
    }
    close(fd);

    // If we sought into the middle of a line, drop the partial first line.
    if (truncated) {
        size_t nl = raw.find('\n');
        if (nl != std::string::npos && nl + 1 < raw.size()) {
            raw.erase(0, nl + 1);
        }
    }

    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t end = raw.find('\n', pos);
        if (end == std::string::npos) end = raw.size();
        std::string segment = raw.substr(pos, end - pos);
        if (!segment.empty() && segment[segment.size() - 1] == '\r') {
            segment.erase(segment.size() - 1);
        }
        std::string clean = sanitize_log_line(segment);
        if (!clean.empty()) lines.push_back(clean);
        pos = (end < raw.size()) ? (end + 1) : raw.size();
    }
    if (lines.size() > max_lines) {
        lines.erase(lines.begin(), lines.begin() + static_cast<std::ptrdiff_t>(lines.size() - max_lines));
    }
    out_lines.swap(lines);
    out_exists = !out_lines.empty();
    return true;
}

inline std::string serialize_native_app_log_json(const std::string& id,
                                                 const std::vector<std::string>& lines,
                                                 bool exists) {
    picojson::object doc;
    doc["version"] = picojson::value(1.0);
    doc["id"] = picojson::value(id);
    doc["exists"] = picojson::value(exists);
    picojson::array arr;
    arr.reserve(lines.size());
    for (size_t i = 0; i < lines.size(); ++i) {
        arr.push_back(picojson::value(lines[i]));
    }
    doc["lines"] = picojson::value(arr);
    return picojson::value(doc).serialize();
}


// Dynamically collect supplemental GIDs from existing root-owned graphics,
// audio, and input device nodes so runAs="ui" apps work across MTK9602 and
// MTK9655 without hardcoded per-model GID tables.
inline void gather_native_app_groups(std::vector<gid_t>& out) {
    out.clear();
    auto add_gid = [&](gid_t gid) {
        if (gid < 100) return;
        for (size_t i = 0; i < out.size(); ++i) {
            if (out[i] == gid) return;
        }
        out.push_back(gid);
    };

    struct NodeProbe {
        const char* path;
        int kind;  // 0=chr(0060), 1=reg(0060), 2=dir(0050), 3=chr(0040)
    };
    static const NodeProbe probes[] = {
        {"/dev/fusion0", 0},
        {"/dev/fb0", 0},
        {"/dev/mali0", 0},
        {"/dev/iommu_mtkd", 0},
        {"/dev/shm/shm_tmp/fusion.0", 1},
        {"/dev/snd/controlC0", 0},
        {"/dev/snd/pcmC0D0p", 0},
        {"/dev/input", 2},
        {"/dev/input/event0", 3},
        {"/dev/input/js0", 3},
    };
    for (size_t i = 0; i < sizeof(probes) / sizeof(probes[0]); ++i) {
        struct stat st = {};
        if (lstat(probes[i].path, &st) != 0) continue;
        if (st.st_uid != 0 || (st.st_mode & 0002) != 0) continue;
        bool ok = false;
        if (probes[i].kind == 0) ok = S_ISCHR(st.st_mode) && (st.st_mode & 0060) == 0060;
        else if (probes[i].kind == 1) ok = S_ISREG(st.st_mode) && st.st_nlink == 1 && (st.st_mode & 0060) == 0060;
        else if (probes[i].kind == 2) ok = S_ISDIR(st.st_mode) && (st.st_mode & 0050) == 0050;
        else if (probes[i].kind == 3) ok = S_ISCHR(st.st_mode) && (st.st_mode & 0040) != 0;
        if (ok) add_gid(st.st_gid);
    }
}

inline std::string default_native_app_data_root(const std::string& apps_dir) {
    if (apps_dir.empty()) return "";
    std::string trimmed = apps_dir;
    while (trimmed.size() > 1 && trimmed.back() == '/') trimmed.pop_back();
    size_t slash = trimmed.rfind('/');
    if (slash == std::string::npos || slash == 0) return "";
    return trimmed.substr(0, slash) + "/app-data";
}

inline int ensure_owned_subdir_at(int parent_fd,
                                  const char* name,
                                  mode_t mode,
                                  uid_t uid,
                                  gid_t gid,
                                  bool do_chown) {
    if (mkdirat(parent_fd, name, mode) != 0 && errno != EEXIST) {
        return -1;
    }
    int fd = openat(parent_fd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return -1;
    struct stat st = {};
    if (fstat(fd, &st) != 0 || !S_ISDIR(st.st_mode)) {
        close(fd);
        return -1;
    }
    if (do_chown) {
        if (fchown(fd, uid, gid) != 0) {
            close(fd);
            return -1;
        }
    }
    (void)fchmod(fd, mode);
    return fd;
}

inline bool prepare_native_app_data_dir(const std::string& data_root,
                                        const std::string& app_id,
                                        uid_t trusted_uid,
                                        bool enforce_ownership,
                                        uid_t owner_uid,
                                        gid_t owner_gid,
                                        bool do_chown,
                                        std::string& out_dir) {
    out_dir.clear();
    if (data_root.empty() || !is_valid_native_app_id(app_id)) return false;

    std::string trimmed = data_root;
    while (trimmed.size() > 1 && trimmed.back() == '/') trimmed.pop_back();
    size_t slash = trimmed.rfind('/');
    if (slash == std::string::npos || slash == 0) return false;
    const std::string parent = trimmed.substr(0, slash);
    const std::string leaf = trimmed.substr(slash + 1);
    if (leaf.empty() || leaf == "." || leaf == "..") return false;

    std::string real_parent;
    std::string err;
    if (!resolve_real_path_checked(parent, trusted_uid, enforce_ownership, real_parent, err)) {
        return false;
    }
    int parent_fd = open(real_parent.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (parent_fd < 0) return false;
    int root_fd = ensure_owned_subdir_at(parent_fd, leaf.c_str(), 0755, trusted_uid, 0, do_chown);
    close(parent_fd);
    if (root_fd < 0) return false;

    int app_fd = ensure_owned_subdir_at(root_fd, app_id.c_str(), 0700, owner_uid, owner_gid, do_chown);
    close(root_fd);
    if (app_fd < 0) return false;

    int cfg_fd = ensure_owned_subdir_at(app_fd, ".config", 0700, owner_uid, owner_gid, do_chown);
    if (cfg_fd >= 0) close(cfg_fd);
    int cache_fd = ensure_owned_subdir_at(app_fd, ".cache", 0700, owner_uid, owner_gid, do_chown);
    if (cache_fd >= 0) close(cache_fd);
    int local_fd = ensure_owned_subdir_at(app_fd, ".local", 0700, owner_uid, owner_gid, do_chown);
    if (local_fd >= 0) {
        int share_fd = ensure_owned_subdir_at(local_fd, "share", 0700, owner_uid, owner_gid, do_chown);
        if (share_fd >= 0) close(share_fd);
        close(local_fd);
    }
    close(app_fd);

    out_dir = real_parent + "/" + leaf + "/" + app_id;
    return true;
}

struct NativeAppRunnerConfig {
    std::string apps_dir;
    std::string app_data_dir;
    std::string runtime_dir;
    uid_t ui_uid;
    gid_t ui_gid;
    uid_t trusted_uid;
    bool enforce_ownership;
    std::string ld_library_path;
    std::vector<std::string> extra_env;
    uint64_t kill_grace_ms;

    NativeAppRunnerConfig()
        : ui_uid(311),
          ui_gid(311),
          trusted_uid(0),
          enforce_ownership(true),
          kill_grace_ms(2500) {}
};

class NativeAppRunner {
public:
    enum Phase {
        Idle = 0,
        Admitted,
        Launching,
        Activating,
        Running,
        Returning
    };

    struct Callbacks {
        std::function<void(const std::string&)> send;
        std::function<bool()> qualify;
        std::function<uint64_t()> now_ms;
        std::function<void(const std::string&)> log_json;
        // Optional spawn/signal/wait overrides for deterministic unit tests.
        std::function<pid_t(const NativeAppManifest&, const std::string& log_path, int& err_out)> spawn;
        std::function<int(pid_t, int)> kill_pgid;
        std::function<pid_t(pid_t, int*, int)> wait_pid;
    };

    NativeAppRunner(const Callbacks& cb, const NativeAppRunnerConfig& cfg)
        : cb_(cb),
          cfg_(cfg),
          phase_(Idle),
          generation_(0),
          child_pid_(-1),
          child_exited_early_(false),
          home_held_(false),
          killing_(false),
          sigkill_sent_(false),
          kill_deadline_ms_(0) {}

    bool is_active() const { return phase_ != Idle; }
    Phase phase() const { return phase_; }
    uint32_t generation() const { return generation_; }
    pid_t child_pid() const { return child_pid_; }
    const std::string& active_route() const { return route_; }

    bool handle(const picojson::object& row) {
        std::string stage;
        if (!json_string(row, "stage", stage) || stage != "session") return false;
        std::string action, detail;
        json_string(row, "action", action);
        json_string(row, "detail", detail);
        uint32_t gen = 0;
        bool has_gen = json_uint32(row, "generation", gen);

        if (action == "prepare" && is_native_app_route(detail)) {
            if (!has_gen || gen == 0) return true;
            if (phase_ != Idle) {
                log_refused(native_app_id_from_route(detail), gen, "already-active");
                send_line("admit " + std::to_string(gen) + " 0\n");
                return true;
            }
            const std::string id = native_app_id_from_route(detail);
            if (!cb_.qualify || !cb_.qualify()) {
                log_refused(id, gen, "not-qualified");
                send_line("admit " + std::to_string(gen) + " 0\n");
                return true;
            }
            NativeAppManifest m;
            std::string err;
            if (!load_native_app_manifest(cfg_.apps_dir, id, cfg_.trusted_uid,
                                          cfg_.enforce_ownership, m, err)) {
                log_refused(id, gen, err.empty() ? "invalid-manifest" : err);
                send_line("admit " + std::to_string(gen) + " 0\n");
                return true;
            }
            manifest_ = m;
            route_ = detail;
            generation_ = gen;
            child_pid_ = -1;
            child_exited_early_ = false;
            return_status_.clear();
            home_held_ = false;
            killing_ = false;
            sigkill_sent_ = false;
            kill_deadline_ms_ = 0;
            phase_ = Admitted;
            send_line("admit " + std::to_string(gen) + " 1\n");
            return true;
        }

        if (phase_ == Idle) return false;

        if (action == "stop" || action == "failure") {
            stop_active();
            reset();
            return true;
        }

        if (action == "phase" && detail == "launcher" && child_pid_ <= 0) {
            if (phase_ == Returning) {
                picojson::object o;
                o["stage"] = picojson::value(std::string("native-app-returned"));
                o["id"] = picojson::value(manifest_.id);
                o["generation"] = picojson::value(double(generation_));
                emit_log(o);
            }
            reset();
            return true;
        }

        if (!has_gen || gen != generation_) return false;

        if (phase_ == Admitted && action == "state") {
            phase_ = Launching;
            send_line("state " + std::to_string(generation_) + " none 1 1\n");
            return true;
        }

        if (phase_ == Launching && action == "launch" && detail == route_) {
            // Re-validate manifest right before exec.
            NativeAppManifest fresh;
            std::string err;
            if (!load_native_app_manifest(cfg_.apps_dir, manifest_.id, cfg_.trusted_uid,
                                          cfg_.enforce_ownership, fresh, err)) {
                log_spawn_failed(manifest_.id, 0, err);
                return_status_ = "spawn-failed";
                child_exited_early_ = true;
                phase_ = Activating;
                send_line("launch " + std::to_string(generation_) + " 1\n");
                return true;
            }
            manifest_ = fresh;
            const std::string log_path = cfg_.runtime_dir.empty()
                ? std::string("")
                : (cfg_.runtime_dir + "/app-" + manifest_.id + ".log");
            int spawn_err = 0;
            pid_t pid = cb_.spawn
                ? cb_.spawn(manifest_, log_path, spawn_err)
                : spawn_posix(manifest_, log_path, spawn_err);
            if (pid <= 0) {
                log_spawn_failed(manifest_.id, spawn_err,
                                 spawn_err ? std::strerror(spawn_err) : "spawn-failed");
                return_status_ = (spawn_err > 0 && spawn_err < 1000)
                    ? ("spawn-failed:" + std::to_string(spawn_err))
                    : std::string("spawn-failed");
                child_pid_ = -1;
                child_exited_early_ = true;
            } else {
                child_pid_ = pid;
                picojson::object o;
                o["stage"] = picojson::value(std::string("native-app-launched"));
                o["id"] = picojson::value(manifest_.id);
                o["generation"] = picojson::value(double(generation_));
                o["pid"] = picojson::value(double(child_pid_));
                o["runAs"] = picojson::value(manifest_.run_as);
                o["homeKey"] = picojson::value(manifest_.home_key);
                if (!log_path.empty()) o["log"] = picojson::value(log_path);
                emit_log(o);
            }
            phase_ = Activating;
            send_line("launch " + std::to_string(generation_) + " 1\n");
            return true;
        }

        if (phase_ == Activating && action == "state") {
            send_line("state " + std::to_string(generation_) + " " + route_ + " 2 1\n");
            return true;
        }

        if (phase_ == Activating && action == "wait-return" && detail == route_) {
            phase_ = Running;
            if (child_exited_early_ || child_pid_ <= 0) {
                begin_return();
            }
            return true;
        }

        return true;
    }

    bool on_route_line(const std::string& line) {
        if (phase_ != Running) return false;
        picojson::value v;
        if (!parse_json(line, v) || !v.is<picojson::object>()) return false;
        return on_route_event(v.get<picojson::object>());
    }

    static int parse_native_home_key(const picojson::object& route, bool& malformed) {
        malformed = false;
        std::string cb, a_hex, b_hex, c_hex;
        if (!json_string(route, "callback", cb) || cb != "key") return 0;
        if (!json_string(route, "a", a_hex) || !json_string(route, "b", b_hex) ||
            !json_string(route, "c", c_hex)) {
            malformed = true;
            return 0;
        }
        std::string a, b, c;
        if (!hex_decode_utf8(b_hex, 10, b) || !hex_decode_utf8(c_hex, 32, c)) {
            malformed = true;
            return 0;
        }
        if (b != "61445") return 0;
        // c is "<key_code>,<key_id>,<flags>"; IR/mstarloopback uses -1/65535, BT/HID uses 102/172.
        const size_t c1 = c.find(',');
        if (c1 == std::string::npos) return 0;
        const size_t c2 = c.find(',', c1 + 1);
        if (c2 == std::string::npos || c.find(',', c2 + 1) != std::string::npos) return 0;
        const std::string code = c.substr(0, c1);
        const std::string key_id = c.substr(c1 + 1, c2 - c1 - 1);
        const std::string flags = c.substr(c2 + 1);
        if (key_id != "63051") return 0;
        if (code != "102" && code != "172" && code != "-1" && code != "65535" && code != "0") return 0;
        if (flags != "761" && flags != "249") return 0;
        if (!hex_decode_utf8(a_hex, 2, a)) {
            malformed = true;
            return 0;
        }
        if (a == "1") return 1;
        if (a == "2") return 2;
        return 0;
    }

    bool on_route_event(const picojson::object& route) {
        if (phase_ != Running || child_pid_ <= 0) return false;
        std::string cb_kind;
        if (!json_string(route, "callback", cb_kind) || cb_kind != "key") return false;
        if (manifest_.home_key != "sigterm" || killing_) return true;

        bool malformed = false;
        int hm = parse_native_home_key(route, malformed);
        if (malformed || hm == 0) return true;

        // Release completes the press (MTK9602); double-press also completes (MTK9655).
        bool complete = home_held_ && (hm == 1 || hm == 2);
        if (hm == 1 && !complete) home_held_ = true;
        if (complete) {
            home_held_ = false;
            request_home_kill(now_ms());
        }
        return true;
    }

    void tick(uint64_t now) {
        if (phase_ == Idle || child_pid_ <= 0) return;
        int st = 0;
        pid_t w = do_waitpid(child_pid_, &st, WNOHANG);
        if (w == child_pid_) {
            log_exit(st);
            if (killing_) {
                return_status_.clear();
            } else if (WIFEXITED(st)) {
                int ec = WEXITSTATUS(st);
                if (ec != 0) return_status_ = "exit:" + std::to_string(ec);
                else return_status_.clear();
            } else if (WIFSIGNALED(st)) {
                int sig = WTERMSIG(st);
                if (sig > 0 && sig <= 64) return_status_ = "signal:" + std::to_string(sig);
                else return_status_.clear();
            }
            child_pid_ = -1;
            if (phase_ == Running) {
                begin_return();
            } else {
                child_exited_early_ = true;
            }
            return;
        }
        if (killing_ && !sigkill_sent_ && now >= kill_deadline_ms_) {
            sigkill_sent_ = true;
            do_kill_pgid(child_pid_, SIGKILL);
            picojson::object o;
            o["stage"] = picojson::value(std::string("native-app-sigkill"));
            o["id"] = picojson::value(manifest_.id);
            o["pid"] = picojson::value(double(child_pid_));
            emit_log(o);
        }
    }

    void stop_active() {
        if (child_pid_ <= 0) return;
        pid_t pid = child_pid_;
        do_kill_pgid(pid, SIGTERM);
        int st = 0;
        bool reaped = false;
        for (int i = 0; i < 60; ++i) {
            if (do_waitpid(pid, &st, WNOHANG) == pid) {
                reaped = true;
                break;
            }
            sleep_ms(25);
        }
        if (!reaped) {
            do_kill_pgid(pid, SIGKILL);
            do_waitpid(pid, &st, 0);
        }
        log_exit(st);
        child_pid_ = -1;
    }

private:
    void send_line(const std::string& line) {
        if (cb_.send) cb_.send(line);
    }

    uint64_t now_ms() const {
        return cb_.now_ms ? cb_.now_ms() : monotonic_ms();
    }

    void emit_log(const picojson::object& o) {
        if (cb_.log_json) cb_.log_json(picojson::value(o).serialize());
    }

    int do_kill_pgid(pid_t pid, int sig) {
        if (cb_.kill_pgid) return cb_.kill_pgid(pid, sig);
        return kill(-pid, sig);
    }

    pid_t do_waitpid(pid_t pid, int* status, int options) {
        if (cb_.wait_pid) return cb_.wait_pid(pid, status, options);
        return waitpid(pid, status, options);
    }

    void request_home_kill(uint64_t now) {
        if (killing_ || child_pid_ <= 0) return;
        killing_ = true;
        sigkill_sent_ = false;
        kill_deadline_ms_ = now + cfg_.kill_grace_ms;
        do_kill_pgid(child_pid_, SIGTERM);
        picojson::object o;
        o["stage"] = picojson::value(std::string("native-app-home-kill"));
        o["id"] = picojson::value(manifest_.id);
        o["pid"] = picojson::value(double(child_pid_));
        o["signal"] = picojson::value(std::string("SIGTERM"));
        emit_log(o);
    }

    void begin_return() {
        phase_ = Returning;
        if (return_status_.empty()) {
            send_line("native-app-return " + std::to_string(generation_) + " " + route_ + "\n");
        } else {
            send_line("native-app-return " + std::to_string(generation_) + " " + route_ + " " + return_status_ + "\n");
        }
    }

    void log_refused(const std::string& id, uint32_t gen, const std::string& reason) {
        picojson::object o;
        o["stage"] = picojson::value(std::string("native-app-refused"));
        o["id"] = picojson::value(id);
        o["generation"] = picojson::value(double(gen));
        o["reason"] = picojson::value(reason);
        emit_log(o);
    }

    void log_spawn_failed(const std::string& id, int err_no, const std::string& reason) {
        picojson::object o;
        o["stage"] = picojson::value(std::string("native-app-spawn-failed"));
        o["id"] = picojson::value(id);
        o["generation"] = picojson::value(double(generation_));
        if (err_no != 0) o["errno"] = picojson::value(double(err_no));
        o["reason"] = picojson::value(reason);
        emit_log(o);
    }

    void log_exit(int st) {
        picojson::object o;
        o["stage"] = picojson::value(std::string("native-app-exit"));
        o["id"] = picojson::value(manifest_.id);
        o["generation"] = picojson::value(double(generation_));
        if (WIFEXITED(st)) {
            o["exitCode"] = picojson::value(double(WEXITSTATUS(st)));
        } else if (WIFSIGNALED(st)) {
            o["signal"] = picojson::value(double(WTERMSIG(st)));
        }
        o["homeKilled"] = picojson::value(killing_);
        emit_log(o);
    }

    void reset() {
        phase_ = Idle;
        generation_ = 0;
        route_.clear();
        manifest_ = NativeAppManifest();
        child_pid_ = -1;
        child_exited_early_ = false;
        return_status_.clear();
        home_held_ = false;
        killing_ = false;
        sigkill_sent_ = false;
        kill_deadline_ms_ = 0;
    }

    pid_t spawn_posix(const NativeAppManifest& m, const std::string& log_path, int& err_out) {
        err_out = 0;
        int err_pipe[2] = {-1, -1};
        if (pipe(err_pipe) != 0) {
            err_out = errno;
            return -1;
        }
        fcntl(err_pipe[0], F_SETFD, FD_CLOEXEC);
        fcntl(err_pipe[1], F_SETFD, FD_CLOEXEC);

        std::vector<gid_t> groups;
        if (m.run_as == "ui") {
            gather_native_app_groups(groups);
        }

        // Build argv and envp before fork() so the child stays async-signal-safe.
        std::vector<std::string> argv_s;
        argv_s.push_back(m.exec_abs);
        for (size_t i = 0; i < m.args.size(); ++i) argv_s.push_back(m.args[i]);
        std::vector<char*> argv_p;
        for (size_t i = 0; i < argv_s.size(); ++i) argv_p.push_back(const_cast<char*>(argv_s[i].c_str()));
        argv_p.push_back(nullptr);

        std::string ld_path;
        for (size_t i = 0; i < m.library_paths.size(); ++i) {
            if (!ld_path.empty()) ld_path.push_back(':');
            ld_path += m.library_paths[i];
        }
        if (!cfg_.ld_library_path.empty()) {
            if (!ld_path.empty()) ld_path.push_back(':');
            ld_path += cfg_.ld_library_path;
        }

        const bool drop_privs = (m.run_as == "ui");
        const bool is_root = (geteuid() == 0);
        const bool enforce = cfg_.enforce_ownership;
        const uid_t ui_uid = cfg_.ui_uid;
        const gid_t ui_gid = cfg_.ui_gid;

        std::string home_dir = m.app_dir;
        const std::string data_root = cfg_.app_data_dir.empty()
            ? default_native_app_data_root(cfg_.apps_dir)
            : cfg_.app_data_dir;
        std::string prepared_data;
        if (!data_root.empty() &&
            prepare_native_app_data_dir(data_root, m.id, cfg_.trusted_uid, enforce,
                                        drop_privs ? ui_uid : 0,
                                        drop_privs ? ui_gid : 0,
                                        is_root, prepared_data)) {
            home_dir = prepared_data;
        }

        std::map<std::string, std::string> env_map;
        env_map["PATH"] = "/usr/local/bin:/usr/bin:/bin:/sbin:/usr/sbin";
        env_map["HOME"] = home_dir;
        env_map["PWD"] = m.app_dir;
        env_map["XDG_CONFIG_HOME"] = home_dir + "/.config";
        env_map["XDG_DATA_HOME"] = home_dir + "/.local/share";
        env_map["XDG_CACHE_HOME"] = home_dir + "/.cache";
        if (!ld_path.empty()) env_map["LD_LIBRARY_PATH"] = ld_path;
        for (size_t i = 0; i < cfg_.extra_env.size(); ++i) {
            size_t eq = cfg_.extra_env[i].find('=');
            if (eq != std::string::npos && eq > 0) {
                env_map[cfg_.extra_env[i].substr(0, eq)] = cfg_.extra_env[i].substr(eq + 1);
            }
        }
        for (std::map<std::string, std::string>::const_iterator it = m.env.begin(); it != m.env.end(); ++it) {
            env_map[it->first] = it->second;
        }
        env_map["ALVIDAA_APP_ID"] = m.id;
        env_map["ALVIDAA_APP_DIR"] = m.app_dir;
        env_map["ALVIDAA_APP_DATA"] = home_dir;
        if (!log_path.empty()) env_map["ALVIDAA_APP_LOG"] = log_path;

        std::vector<std::string> env_s;
        for (std::map<std::string, std::string>::const_iterator it = env_map.begin(); it != env_map.end(); ++it) {
            env_s.push_back(it->first + "=" + it->second);
        }
        std::vector<char*> env_p;
        for (size_t i = 0; i < env_s.size(); ++i) env_p.push_back(const_cast<char*>(env_s[i].c_str()));
        env_p.push_back(nullptr);

        const pid_t parent_pid = getpid();
        pid_t pid = fork();
        if (pid < 0) {
            err_out = errno;
            close(err_pipe[0]);
            close(err_pipe[1]);
            return -1;
        }
        if (pid == 0) {
            close(err_pipe[0]);
            auto fail_child = [&](int e) {
                ssize_t u = write(err_pipe[1], &e, sizeof(e));
                (void)u;
                _exit(127);
            };

            setsid();
            prctl(PR_SET_PDEATHSIG, SIGKILL);
            if (getppid() != parent_pid) _exit(127);
            signal(SIGTERM, SIG_DFL);
            signal(SIGINT, SIG_DFL);
            signal(SIGUSR1, SIG_DFL);
            signal(SIGPIPE, SIG_DFL);

            int devnull = open("/dev/null", O_RDWR);
            if (devnull >= 0) {
                dup2(devnull, STDIN_FILENO);
            }
            int log_fd = -1;
            if (!log_path.empty()) {
                unlink(log_path.c_str());
                log_fd = open(log_path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0644);
            }
            if (log_fd >= 0) {
                dup2(log_fd, STDOUT_FILENO);
                dup2(log_fd, STDERR_FILENO);
            } else if (devnull >= 0) {
                dup2(devnull, STDOUT_FILENO);
                dup2(devnull, STDERR_FILENO);
            }
            if (devnull > 2) close(devnull);
            if (log_fd > 2) close(log_fd);

            for (int fd = 3; fd < 256; ++fd) {
                if (fd != err_pipe[1]) close(fd);
            }

            if (chdir(m.app_dir.c_str()) != 0) fail_child(errno);

            if (drop_privs) {
                if (is_root) {
                    const gid_t* gptr = groups.empty() ? nullptr : &groups[0];
                    if (setgroups(groups.size(), gptr) != 0) fail_child(errno);
                    if (setgid(ui_gid) != 0) fail_child(errno);
                    if (setuid(ui_uid) != 0) fail_child(errno);
                } else if (enforce) {
                    fail_child(EPERM);
                }
                prctl(PR_SET_PDEATHSIG, SIGKILL);
                if (getppid() != parent_pid) _exit(127);
                prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
            }

            execve(m.exec_abs.c_str(), &argv_p[0], &env_p[0]);
            fail_child(errno);
        }

        close(err_pipe[1]);
        int child_err = 0;
        ssize_t n = 0;
        do {
            n = read(err_pipe[0], &child_err, sizeof(child_err));
        } while (n < 0 && errno == EINTR);
        close(err_pipe[0]);

        if (n == static_cast<ssize_t>(sizeof(child_err))) {
            int st = 0;
            waitpid(pid, &st, 0);
            err_out = child_err;
            return -1;
        }
        return pid;
    }

    Callbacks cb_;
    NativeAppRunnerConfig cfg_;
    Phase phase_;
    uint32_t generation_;
    std::string route_;
    NativeAppManifest manifest_;
    pid_t child_pid_;
    bool child_exited_early_;
    std::string return_status_;
    bool home_held_;
    bool killing_;
    bool sigkill_sent_;
    uint64_t kill_deadline_ms_;
};

}  // namespace supervisor
}  // namespace alvidaa
