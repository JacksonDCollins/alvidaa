#pragma once

// C++11 port of native_catalog.cjs: metadata-only atomic catalog publisher.
// Reads vendor launcher metadata safely (O_NOFOLLOW + stat invariance) and
// atomically publishes catalog.json into the UID 311 UI state directory.

#include "app_profile.hpp"
#include "hex_json.hpp"
#include "native_apps.hpp"
#include "process_guard.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <set>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace alvidaa {
namespace supervisor {

struct CatalogPaths {
    std::string cloud_path;
    std::string installed_path;
    std::string backup_path;
    std::string locked_path;
    std::string hotel_path;
    bool enforce_ownership;

    CatalogPaths()
        : cloud_path("/APPS/hisenseUI_applications/UI/launcher/AllAppsData"),
          installed_path("/APPS/websdk/Appinfo.json"),
          backup_path("/APPS/hisenseUI_applications/UI/launcher/brugerInfo.json"),
          locked_path("/APPS/hisenseUI_applications/UI/launcher/lockedAppsData"),
          hotel_path("/APPS/hisenseUI_applications/UI/launcher/hotelLockedApp.txt"),
          enforce_ownership(true) {}
};

inline bool is_valid_catalog_app_id(const std::string& id) {
    return is_decimal_digits(id, 1, 9, false);
}

inline bool is_valid_icon_key(const std::string& k) {
    if (k.empty() || k.size() > 80) return false;
    for (size_t i = 0; i < k.size(); ++i) {
        char c = k[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

inline bool is_valid_photo_key(const std::string& k) {
    if (k.size() != 70 || k.compare(0, 6, "photo_") != 0) return false;
    for (size_t i = 6; i < k.size(); ++i) {
        char c = k[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

inline bool build_catalog_snapshot(const picojson::value& cloud,
                                   const picojson::value& installed,
                                   const picojson::value& backup,
                                   const picojson::value& locked,
                                   const picojson::value& hotel,
                                   const picojson::value& seed,
                                   const std::map<std::string, std::string>& artwork,
                                   const std::set<std::string>& launchable,
                                   std::string& out_json,
                                   const std::vector<SideLoadedTile>& side_loaded = std::vector<SideLoadedTile>(),
                                   size_t* skipped_rows = nullptr,
                                   const std::vector<NativeAppManifest>& native_apps = std::vector<NativeAppManifest>(),
                                   const std::map<std::string, std::string>& native_icons = std::map<std::string, std::string>()) {
    size_t skipped = 0;
    if (!cloud.is<picojson::object>() || !installed.is<picojson::object>() ||
        !backup.is<picojson::object>() || !locked.is<picojson::object>() ||
        !hotel.is<picojson::object>() || !seed.is<picojson::object>()) {
        return false;
    }
    const picojson::object& locked_obj = locked.get<picojson::object>();
    const picojson::object& hotel_obj = hotel.get<picojson::object>();
    const picojson::object& seed_obj = seed.get<picojson::object>();

    std::map<std::string, std::string> icons;
    picojson::object::const_iterator seed_apps_it = seed_obj.find("apps");
    if (seed_apps_it != seed_obj.end()) {
        if (!seed_apps_it->second.is<picojson::array>()) return false;
        const picojson::array& sapps = seed_apps_it->second.get<picojson::array>();
        if (sapps.size() > 128) return false;
        for (size_t i = 0; i < sapps.size(); ++i) {
            if (!sapps[i].is<picojson::object>()) continue;
            const picojson::object& o = sapps[i].get<picojson::object>();
            picojson::object::const_iterator id_it = o.find("id");
            std::string icon_key;
            if (id_it != o.end() && json_string(o, "iconKey", icon_key) && is_valid_icon_key(icon_key)) {
                std::string sid = json_stringify_id(id_it->second);
                if (!sid.empty()) icons[sid] = icon_key;
            }
        }
    }

    if (artwork.size() > 128) return false;
    for (std::map<std::string, std::string>::const_iterator it = artwork.begin(); it != artwork.end(); ++it) {
        if (!is_valid_catalog_app_id(it->first) || !is_valid_photo_key(it->second)) return false;
        icons[it->first] = it->second;
    }

    // Preserve insertion order (like JS Map) while allowing later sources to override by ID.
    std::vector<std::string> order;
    std::map<std::string, picojson::object> apps_map;

    // One bad or duplicate row is skipped, not fatal: it used to drop the whole catalogue
    // (MTK9655 Appinfo.json rows with Id "psx", rtype-cpu). Container shapes stay strict.
    auto add_app = [&](const picojson::value& id_val, const picojson::value& name_val, std::set<std::string>& seen) {
        if (id_val.is<std::string>() && id_val.get<std::string>() == "vidaa-home") return;
        std::string id = json_stringify_id(id_val);
        if (!is_valid_catalog_app_id(id) || !seen.insert(id).second) {
            ++skipped;
            return;
        }
        if (id == "206") return;
        if (!name_val.is<std::string>() || !is_valid_app_label(name_val.get<std::string>())) {
            ++skipped;
            return;
        }
        const std::string& name = name_val.get<std::string>();
        picojson::object row;
        row["id"] = picojson::value(id);
        row["name"] = picojson::value(name);
        bool is_locked = (locked_obj.find(id) != locked_obj.end()) || (hotel_obj.find(id) != hotel_obj.end());
        row["locked"] = picojson::value(is_locked);
        if (launchable.find(id) != launchable.end()) {
            row["launchable"] = picojson::value(true);
        }
        std::map<std::string, std::string>::const_iterator icon_it = icons.find(id);
        if (icon_it != icons.end()) {
            row["iconKey"] = picojson::value(icon_it->second);
        }
        if (apps_map.find(id) == apps_map.end()) {
            order.push_back(id);
        }
        apps_map[id] = row;
    };

    const picojson::object& cloud_obj = cloud.get<picojson::object>();
    picojson::object::const_iterator cols_it = cloud_obj.find("columns");
    if (cols_it != cloud_obj.end()) {
        if (!cols_it->second.is<picojson::array>()) return false;
        const picojson::array& cols = cols_it->second.get<picojson::array>();
        if (cols.size() > 128) return false;
        if (!cols.empty() && cols[0].is<picojson::object>()) {
            const picojson::object& col0 = cols[0].get<picojson::object>();
            picojson::object::const_iterator tiles_it = col0.find("tiles");
            if (tiles_it != col0.end()) {
                if (!tiles_it->second.is<picojson::array>()) return false;
                const picojson::array& tiles = tiles_it->second.get<picojson::array>();
                if (tiles.size() > 128) return false;
                std::set<std::string> cloud_seen;
                for (size_t i = 0; i < tiles.size(); ++i) {
                    if (!tiles[i].is<picojson::object>()) {
                        ++skipped;
                        continue;
                    }
                    const picojson::object& tile = tiles[i].get<picojson::object>();
                    picojson::object::const_iterator ai = tile.find("appInfo");
                    if (ai == tile.end() || !ai->second.is<picojson::object>()) continue;
                    const picojson::object& app_info = ai->second.get<picojson::object>();
                    picojson::object::const_iterator url_it = app_info.find("url");
                    if (url_it == app_info.end() || !url_it->second.is<std::string>() || url_it->second.get<std::string>().empty()) {
                        continue;
                    }
                    picojson::object::const_iterator uid_it = app_info.find("unifiedAppName");
                    picojson::value id_v = (uid_it != app_info.end()) ? uid_it->second : picojson::value();
                    picojson::value title_v;
                    picojson::object::const_iterator si = tile.find("showInfo");
                    if (si != tile.end() && si->second.is<picojson::object>()) {
                        const picojson::object& show = si->second.get<picojson::object>();
                        picojson::object::const_iterator ti = show.find("title");
                        if (ti != show.end()) title_v = ti->second;
                    }
                    add_app(id_v, title_v, cloud_seen);
                }
            }
        }
    }

    const picojson::object& inst_obj = installed.get<picojson::object>();
    const picojson::object& back_obj = backup.get<picojson::object>();
    const picojson::value* local_ptr = nullptr;
    picojson::object::const_iterator inst_it = inst_obj.find("AppInfo");
    if (inst_it != inst_obj.end() && !inst_it->second.is<picojson::null>()) {
        local_ptr = &inst_it->second;
    } else {
        picojson::object::const_iterator back_it = back_obj.find("storeApps");
        if (back_it != back_obj.end() && !back_it->second.is<picojson::null>()) {
            local_ptr = &back_it->second;
        }
    }
    if (local_ptr != nullptr) {
        if (!local_ptr->is<picojson::array>()) return false;
        const picojson::array& local_arr = local_ptr->get<picojson::array>();
        if (local_arr.size() > 128) return false;
        std::set<std::string> local_seen;
        for (size_t i = 0; i < local_arr.size(); ++i) {
            if (!local_arr[i].is<picojson::object>()) {
                ++skipped;
                continue;
            }
            const picojson::object& row = local_arr[i].get<picojson::object>();
            picojson::object::const_iterator id_it = row.find("Id");
            picojson::object::const_iterator title_it = row.find("Title");
            picojson::value id_v = (id_it != row.end()) ? id_it->second : picojson::value();
            picojson::value title_v = (title_it != row.end()) ? title_it->second : picojson::value();
            // Side-loaded tiles are listed below, from the parsed and policy-checked set.
            if (id_v.is<std::string>() && is_side_loaded_tile_appinfo_id(id_v.get<std::string>())) continue;
            add_app(id_v, title_v, local_seen);
        }
    }

    for (size_t i = 0; i < side_loaded.size() && i < kMaxSideLoadedTiles && apps_map.size() < 128; ++i) {
        const SideLoadedTile& tile = side_loaded[i];
        if (!is_side_loaded_tile_id(tile.id) || apps_map.find(tile.id) != apps_map.end()) continue;
        picojson::object row;
        row["id"] = picojson::value(tile.id);
        row["name"] = picojson::value(tile.title);
        row["locked"] = picojson::value(false);
        row["launchable"] = picojson::value(true);
        order.push_back(tile.id);
        apps_map[tile.id] = row;
    }

    for (size_t i = 0; i < native_apps.size() && i < kMaxNativeApps && apps_map.size() < 128; ++i) {
        const NativeAppManifest& app = native_apps[i];
        if (!app.valid || !is_native_app_route(app.tile_id) ||
            apps_map.find(app.tile_id) != apps_map.end()) {
            continue;
        }
        picojson::object row;
        row["id"] = picojson::value(app.tile_id);
        row["name"] = picojson::value(app.name);
        row["locked"] = picojson::value(false);
        row["launchable"] = picojson::value(true);
        row["runAs"] = picojson::value(app.run_as);
        row["homeKey"] = picojson::value(app.home_key);
        std::map<std::string, std::string>::const_iterator icon_it = native_icons.find(app.tile_id);
        if (icon_it != native_icons.end() && is_valid_photo_key(icon_it->second)) {
            row["iconKey"] = picojson::value(icon_it->second);
        }
        order.push_back(app.tile_id);
        apps_map[app.tile_id] = row;
    }

    if (skipped_rows) *skipped_rows = skipped;
    if (apps_map.size() > 128) return false;

    picojson::array apps_out;
    apps_out.reserve(order.size());
    for (size_t i = 0; i < order.size(); ++i) {
        apps_out.push_back(picojson::value(apps_map[order[i]]));
    }

    picojson::array inputs_out;
    picojson::object::const_iterator seed_in_it = seed_obj.find("inputs");
    if (seed_in_it != seed_obj.end()) {
        if (!seed_in_it->second.is<picojson::array>()) return false;
        const picojson::array& sin = seed_in_it->second.get<picojson::array>();
        if (sin.size() > 128) return false;
        inputs_out = sin;
    }

    picojson::object doc;
    doc["version"] = picojson::value(1.0);
    doc["snapshot"] = picojson::value(true);
    doc["apps"] = picojson::value(apps_out);
    doc["inputs"] = picojson::value(inputs_out);
    std::string serialized = picojson::value(doc).serialize();
    if (serialized.size() > 131072) return false;
    out_json.swap(serialized);
    return true;
}

class NativeCatalog {
public:
    NativeCatalog(const std::string& state_dir,
                  const picojson::value& seed,
                  const CatalogPaths& paths = CatalogPaths(),
                  const BrowserApps* browser_apps = nullptr)
        : state_dir_(state_dir),
          seed_(seed),
          paths_(paths),
          browser_apps_(browser_apps),
          native_apps_uid_(0),
          dir_dev_(0),
          dir_ino_(0),
          valid_(false),
          skipped_rows_(0),
          side_loaded_tiles_(0),
          side_loaded_tiles_refused_(0),
          native_apps_(0),
          native_apps_refused_(0) {
        struct stat st = {};
        const size_t slash = state_dir_.rfind('/');
        std::string err, parent;
        struct stat parent_st = {};
        if (slash != std::string::npos && slash > 0 && state_dir_.substr(slash + 1) != ".." &&
            state_dir_.substr(slash + 1) != "." && slash + 1 < state_dir_.size() &&
            resolve_trusted_path(state_dir_.substr(0, slash), geteuid(), parent, err) &&
            stat(parent.c_str(), &parent_st) == 0 && S_ISDIR(parent_st.st_mode) &&
            parent_st.st_uid == geteuid() && !(parent_st.st_mode & 0022) &&
            lstat(state_dir_.c_str(), &st) == 0 && S_ISDIR(st.st_mode) &&
            parent_st.st_dev == st.st_dev && (st.st_mode & 0077) == 0) {
            staging_base_ = parent + "/.alvidaa-catalog";
            dir_dev_ = st.st_dev;
            dir_ino_ = st.st_ino;
            valid_ = true;
        }
    }

    bool valid() const { return valid_; }
    // Counts from the last successful refresh, for the native-catalog log row.
    size_t skipped_rows() const { return skipped_rows_; }
    size_t side_loaded_tiles() const { return side_loaded_tiles_; }
    size_t side_loaded_tiles_refused() const { return side_loaded_tiles_refused_; }
    size_t native_apps() const { return native_apps_; }
    size_t native_apps_refused() const { return native_apps_refused_; }

    void set_native_apps_dir(const std::string& dir, uid_t trusted_uid = 0) {
        native_apps_dir_ = dir;
        native_apps_uid_ = trusted_uid;
    }

    bool set_artwork(const std::map<std::string, std::string>& icons) {
        if (icons.size() > 128) return false;
        for (std::map<std::string, std::string>::const_iterator it = icons.begin(); it != icons.end(); ++it) {
            if (!is_valid_catalog_app_id(it->first) || !is_valid_photo_key(it->second)) return false;
        }
        artwork_ = icons;
        return true;
    }

    bool publish(const std::string& raw_seed) {
        return valid_ && write_atomic_file(state_dir_ + "/catalog.json", raw_seed, 0444, staging_base_);
    }

    bool publish_native_log(const std::string& body) {
        return valid_ && write_atomic_file(state_dir_ + "/native-app-log.json", body, 0444, staging_base_);
    }

    void remove_native_log() {
        if (!valid_) return;
        unlink((state_dir_ + "/native-app-log.json").c_str());
    }

    bool refresh() {
        if (!valid_) return false;
        struct stat dir_st = {};
        if (lstat(state_dir_.c_str(), &dir_st) != 0 || !S_ISDIR(dir_st.st_mode) ||
            dir_st.st_dev != dir_dev_ || dir_st.st_ino != dir_ino_ || (dir_st.st_mode & 0077) != 0) {
            return false;
        }

        picojson::value cloud, installed, backup, locked, hotel;
        if (!read_vendor(paths_.cloud_path, 311, 311, false, cloud)) return false;
        if (!read_vendor(paths_.installed_path, kInstalledAppsUid, kInstalledAppsGid, true, installed,
                         browser_apps_ && browser_apps_->paths().installed_apps_alt_owner, kInstalledAppsAltUid)) {
            return false;
        }
        if (!read_vendor(paths_.backup_path, 311, 311, true, backup)) return false;
        if (!read_vendor(paths_.locked_path, 311, 311, true, locked)) return false;
        if (!read_vendor(paths_.hotel_path, 311, 311, true, hotel)) return false;

        std::set<std::string> launch;
        if (browser_apps_ != nullptr) {
            launch = browser_apps_->launchable(cloud);
        }

        std::vector<SideLoadedTile> tiles;
        size_t tiles_refused = 0;
        if (browser_apps_ != nullptr) {
            tiles_refused = parse_side_loaded_tiles(installed, browser_apps_->paths().side_loaded_tiles, tiles);
        }

        std::vector<NativeAppManifest> native_list;
        size_t native_refused = 0;
        std::map<std::string, std::string> native_icons;
        if (!native_apps_dir_.empty()) {
            scan_native_apps(native_apps_dir_, native_apps_uid_, paths_.enforce_ownership,
                             native_list, &native_refused);
            stage_native_icons(native_list, native_icons);
        }

        std::string json;
        size_t skipped = 0;
        if (!build_catalog_snapshot(cloud, installed, backup, locked, hotel, seed_, artwork_, launch, json,
                                    tiles, &skipped, native_list, native_icons)) {
            return false;
        }
        skipped_rows_ = skipped;
        side_loaded_tiles_ = tiles.size();
        side_loaded_tiles_refused_ = tiles_refused;
        native_apps_ = native_list.size();
        native_apps_refused_ = native_refused;
        if (json == previous_) return true;

        if (!publish(json)) return false;
        previous_ = json;
        return true;
    }

private:
    void stage_native_icons(const std::vector<NativeAppManifest>& native_list,
                            std::map<std::string, std::string>& out_icons) {
        std::set<std::string> active_keys;
        for (size_t i = 0; i < native_list.size() && i < kMaxNativeApps; ++i) {
            const NativeAppManifest& app = native_list[i];
            if (!app.valid || app.icon_abs.empty()) continue;
            FileReadPolicy ip;
            ip.max_bytes = kMaxNativeIconBytes;
            ip.check_uid = paths_.enforce_ownership;
            ip.uid = native_apps_uid_;
            ip.check_nlink_one = true;
            ip.forbidden_mode_bits = 0002;
            ip.require_utf8 = false;
            std::string raw;
            if (!read_file_checked(app.icon_abs, ip, raw) || !is_valid_fra_icon_bytes(raw)) continue;
            const std::string key = "photo_" + sha256_hex(raw);
            if (!is_valid_photo_key(key)) continue;
            const std::string dst = state_dir_ + "/" + key + ".rgba";
            struct stat st = {};
            bool already_staged = (lstat(dst.c_str(), &st) == 0 && S_ISREG(st.st_mode) &&
                                   static_cast<size_t>(st.st_size) == raw.size());
            if (!already_staged && !write_atomic_file(dst, raw, 0444, staging_base_)) continue;
            out_icons[app.tile_id] = key;
            active_keys.insert(key);
        }
        for (std::set<std::string>::const_iterator it = staged_native_icon_keys_.begin();
             it != staged_native_icon_keys_.end(); ++it) {
            if (active_keys.find(*it) == active_keys.end()) {
                unlink((state_dir_ + "/" + *it + ".rgba").c_str());
            }
        }
        staged_native_icon_keys_.swap(active_keys);
    }

    bool read_vendor(const std::string& path, uid_t uid, gid_t gid, bool optional, picojson::value& out,
                     bool allow_alt_uid = false, uid_t alt_uid = 0) const {
        FileReadPolicy p;
        p.max_bytes = 1048576;
        p.check_uid = paths_.enforce_ownership;
        p.uid = uid;
        p.allow_alt_uid = allow_alt_uid;
        p.alt_uid = alt_uid;
        p.check_gid = paths_.enforce_ownership;
        p.gid = gid;
        p.check_nlink_one = true;
        p.forbidden_mode_bits = 0002;
        p.require_utf8 = true;
        std::string raw;
        int err = 0;
        if (!read_file_checked(path, p, raw, &err)) {
            if (optional && err == ENOENT) {
                out = picojson::value(picojson::object());
                return true;
            }
            return false;
        }
        return parse_json(raw, out) && out.is<picojson::object>();
    }

    std::string state_dir_;
    picojson::value seed_;
    CatalogPaths paths_;
    const BrowserApps* browser_apps_;
    std::string native_apps_dir_;
    uid_t native_apps_uid_;
    dev_t dir_dev_;
    ino_t dir_ino_;
    bool valid_;
    std::string staging_base_;
    size_t skipped_rows_;
    size_t side_loaded_tiles_;
    size_t side_loaded_tiles_refused_;
    size_t native_apps_;
    size_t native_apps_refused_;
    std::string previous_;
    std::map<std::string, std::string> artwork_;
    std::set<std::string> staged_native_icon_keys_;
};

}  // namespace supervisor
}  // namespace alvidaa
