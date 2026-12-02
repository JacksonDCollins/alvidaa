#!/usr/bin/env python3
"""Offline host unit tests for supervisor C++11 headers: sha256, hex_json, app_profile, catalog, broker."""

from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent

CPP_HARNESS = r'''
#include "supervisor/sha256.hpp"
#include "supervisor/hex_json.hpp"
#include "supervisor/app_profile.hpp"
#include "supervisor/catalog.hpp"
#include "supervisor/broker.hpp"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace alvidaa::supervisor;

static void write_file(const std::string& p, const std::string& content, mode_t mode = 0640) {
    std::ofstream f(p.c_str(), std::ios::binary | std::ios::trunc);
    assert(f.good());
    f.write(content.data(), static_cast<std::streamsize>(content.size()));
    f.close();
    assert(chmod(p.c_str(), mode) == 0);
}

static std::string read_file(const std::string& p) {
    std::ifstream f(p.c_str(), std::ios::binary);
    assert(f.good());
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

static void test_sha256(const std::string& tmp) {
    assert(sha256_hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    assert(sha256_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    std::string long_msg = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    assert(sha256_hex(long_msg) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

    std::string f = tmp + "/hash_test.bin";
    write_file(f, "abc", 0600);
    std::string digest;
    assert(sha256_file(f, digest));
    assert(digest == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    std::string link = tmp + "/hash_link.bin";
    assert(symlink(f.c_str(), link.c_str()) == 0);
    assert(!sha256_file(link, digest));  // O_NOFOLLOW must refuse symlinks.
}

static void test_decode_model_object() {
    std::vector<std::string> keys;
    keys.push_back("sessionId");
    keys.push_back("sourceName");
    std::map<std::string, std::string> out;

    assert(decode_model_object(hex_encode("{\"sessionId\":\"100\",\"sourceName\":\"browser\"}"), keys, out));
    assert(out["sessionId"] == "100" && out["sourceName"] == "browser");

    // Reject duplicate keys, escapes, unknown keys, uppercase hex, bad chars.
    assert(!decode_model_object(hex_encode("{\"sessionId\":\"1\",\"sessionId\":\"2\",\"sourceName\":\"dmp\"}"), keys, out));
    assert(!decode_model_object(hex_encode("{\"sessionId\":\"1\\u0030\",\"sourceName\":\"dmp\"}"), keys, out));
    assert(!decode_model_object(hex_encode("{\"sessionId\":\"1\",\"extra\":\"x\"}"), keys, out));
    assert(!decode_model_object("7B7D", keys, out));
    assert(!decode_model_object(hex_encode("{\"sessionId\":\"1 2\",\"sourceName\":\"dmp\"}"), keys, out));
}

static void test_app_profile_and_catalog(const std::string& tmp) {
    assert(mkdir((tmp + "/configs").c_str(), 0755) == 0);
    assert(mkdir((tmp + "/shadow1").c_str(), 0755) == 0);
    assert(mkdir((tmp + "/shadow2").c_str(), 0755) == 0);
    assert(mkdir((tmp + "/state").c_str(), 0700) == 0);

    const std::string all_apps = R"({
      "columns": [{
        "tiles": [
          {"appInfo":{"unifiedAppName":"42","url":"https://app.plex.tv/tv-vidaa","openMode":"98","packaged":0,"configUrlDownload":0},"showInfo":{"title":"Plex"}},
          {"appInfo":{"unifiedAppName":"100","url":"https://disneyplus.example/tv","openMode":"99","packaged":0,"configUrlDownload":0},"showInfo":{"title":"Disney+"}},
          {"appInfo":{"unifiedAppName":"3","url":"https://youtube.example/tv","openMode":"98","packaged":0,"configUrlDownload":0},"showInfo":{"title":"YouTube"}},
          {"appInfo":{"unifiedAppName":"2","url":"https://prime.example/tv","openMode":"98","packaged":0,"configUrlDownload":0},"showInfo":{"title":"Prime Video"}},
          {"appInfo":{"unifiedAppName":"16","url":"https://tvbrowser.example","openMode":"98","packaged":0,"configUrlDownload":0},"showInfo":{"title":"TV Browser"}},
          {"appInfo":{"unifiedAppName":"206","url":"https://launcher.local","openMode":"98","packaged":0,"configUrlDownload":0},"showInfo":{"title":"Launcher"}}
        ]
      }]
    })";
    write_file(tmp + "/AllAppsData", all_apps, 0644);
    write_file(tmp + "/appconfig_index.json", "[]", 0644);
    write_file(tmp + "/appinfo.json", "[]", 0644);
    write_file(tmp + "/configs/100_config.json", "{\"isGameApplication\":true,\"name\":\"disney\"}", 0640);
    write_file(tmp + "/vidaaAdsClientID", "[{\"id\":\"plex-key\",\"cid\":\"abc123\"},{\"id\":\"other\",\"cid\":\"zzz\"}]", 0640);
    write_file(tmp + "/lockedAppsData", "{\"100\":true}", 0644);

    AppPaths ap;
    ap.catalog_path = tmp + "/AllAppsData";
    ap.config_index_path = tmp + "/appconfig_index.json";
    ap.packages_path = tmp + "/appinfo.json";
    ap.webengine_config_dir = tmp + "/configs";
    ap.shadow_dir_1 = tmp + "/shadow1";
    ap.shadow_dir_2 = tmp + "/shadow2";
    ap.ads_cache_path = tmp + "/vidaaAdsClientID";
    ap.enforce_ownership = false;
    ap.skip_firmware_pins = true;

    BrowserApps ba(ap);
    ResolvedApp disney = ba.resolve("100");
    assert(disney.valid && !disney.is_native && disney.store_type == 99 && disney.url == "https://disneyplus.example/tv");
    ResolvedApp disney_launch;
    assert(ba.launch_fields(disney, disney_launch));
    assert(disney_launch.is_game_app);
    assert(disney_launch.config.find("disney") != std::string::npos);

    // Shadow config blocks browser resolution.
    write_file(tmp + "/shadow1/100_config.json", "{}", 0644);
    assert(!ba.resolve("100").valid);
    assert(unlink((tmp + "/shadow1/100_config.json").c_str()) == 0);
    assert(ba.resolve("100").valid);

    // Native families: YouTube (recordUrl=false) & Prime Video (recordUrl=true).
    ResolvedApp yt = ba.resolve("3");
    assert(yt.valid && yt.is_native && yt.source_name == "youtube" && yt.url.empty());
    ResolvedApp prime = ba.resolve("2");
    assert(prime.valid && prime.is_native && prime.source_name == "amazon" && prime.url == "https://prime.example/tv");

    // Non-browser system IDs refused.
    assert(!ba.resolve("16").valid);
    assert(!ba.resolve("206").valid);
    assert(!ba.resolve("42").valid);  // Plex uses its own pinned path.

    // Catalog publication.
    CatalogPaths cp;
    cp.cloud_path = tmp + "/AllAppsData";
    cp.installed_path = tmp + "/Appinfo.json";
    cp.backup_path = tmp + "/brugerInfo.json";
    cp.locked_path = tmp + "/lockedAppsData";
    cp.hotel_path = tmp + "/hotelLockedApp.txt";
    cp.enforce_ownership = false;

    picojson::value seed;
    assert(parse_json("{\"apps\":[{\"id\":\"42\",\"iconKey\":\"plex_seed\"}],\"inputs\":[{\"id\":\"HDMI1\",\"name\":\"HDMI 1\"}]}", seed));
    NativeCatalog cat(tmp + "/state", seed, cp, &ba);
    assert(cat.valid());
    std::map<std::string, std::string> art;
    art["3"] = "photo_" + std::string(64, 'a');
    assert(cat.set_artwork(art));
    assert(cat.refresh());

    picojson::value pub;
    assert(parse_json(read_file(tmp + "/state/catalog.json"), pub) && pub.is<picojson::object>());
    const picojson::array& apps = pub.get<picojson::object>().at("apps").get<picojson::array>();
    // 206 excluded -> 5 apps: 42, 100, 3, 2, 16
    assert(apps.size() == 5);
    bool saw_100_locked_launchable = false;
    bool saw_3_art = false;
    for (size_t i = 0; i < apps.size(); ++i) {
        const picojson::object& a = apps[i].get<picojson::object>();
        std::string id = a.at("id").get<std::string>();
        assert(id != "206");
        if (id == "100") {
            assert(a.at("locked").get<bool>() == true);
            assert(a.at("launchable").get<bool>() == true);
            saw_100_locked_launchable = true;
        }
        if (id == "3") {
            assert(a.at("iconKey").get<std::string>() == "photo_" + std::string(64, 'a'));
            assert(a.at("launchable").get<bool>() == true);
            saw_3_art = true;
        }
    }
    assert(saw_100_locked_launchable && saw_3_art);
}

static void test_broker_lifecycles(const std::string& tmp) {
    AppPaths ap;
    ap.catalog_path = tmp + "/AllAppsData";
    ap.config_index_path = tmp + "/appconfig_index.json";
    ap.packages_path = tmp + "/appinfo.json";
    ap.webengine_config_dir = tmp + "/configs";
    ap.shadow_dir_1 = tmp + "/shadow1";
    ap.shadow_dir_2 = tmp + "/shadow2";
    ap.ads_cache_path = tmp + "/vidaaAdsClientID";
    ap.enforce_ownership = false;
    ap.skip_firmware_pins = true;
    BrowserApps ba(ap);

    std::vector<std::string> sent;
    std::vector<std::string> logs;
    uint64_t fake_now = 1700000000000ULL;

    NativeBroker::Callbacks cb;
    cb.send = [&](const std::string& line) { sent.push_back(line); };
    cb.qualify = [](const std::string&) { return true; };
    cb.now_ms = [&]() { return fake_now; };
    cb.log_json = [&](const std::string& line) { logs.push_back(line); };

    NativeBroker broker(cb, &ba, true);

    // 1) Generation 1: Plex (42) launch + ads reply + Exit key return.
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"prepare\",\"generation\":1,\"detail\":\"42\"}"));
    assert(sent.back() == "model-snapshot 1\n");

    std::string idle_cur = hex_encode("{\"sessionId\":\"1\",\"sourceName\":\"dmp\"}");
    std::string idle_st = hex_encode("{\"appId\":\"launcher\",\"appStatus\":\"registered\"}");
    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":1,\"revision\":10,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":true,\"currentHex\":\"" + idle_cur + "\",\"statusHex\":\"" + idle_st + "\"}"));
    assert(sent.back() == "admit 1 1\n");

    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"state\",\"generation\":1,\"detail\":\"42\"}"));
    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":1,\"revision\":10,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":true,\"currentHex\":\"" + idle_cur + "\",\"statusHex\":\"" + idle_st + "\"}"));
    assert(sent.back() == "state 1 none 10 1\n");

    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"launch\",\"generation\":1,\"detail\":\"42\"}"));
    assert(sent.back() == "model-launch 1 1700000000000\n");

    assert(broker.handle_line("{\"stage\":\"native-model-submitted\",\"generation\":1,\"request\":55}"));
    assert(sent.back() == "launch 1 1\n");

    std::string plex_cur = hex_encode("{\"sessionId\":\"1700000000000\",\"sourceName\":\"browser\"}");
    std::string plex_st = hex_encode("{\"appId\":\"42\",\"appStatus\":\"started\"}");
    assert(broker.handle_line("{\"stage\":\"native-model-event\",\"revision\":11,\"kind\":0,\"valueHex\":\"" + plex_cur + "\"}"));
    assert(broker.handle_line("{\"stage\":\"native-model-event\",\"revision\":12,\"kind\":1,\"valueHex\":\"" + plex_st + "\"}"));
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"state\",\"generation\":1,\"detail\":\"42\"}"));
    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":1,\"revision\":12,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":false,\"currentHex\":\"" + plex_cur + "\",\"statusHex\":\"" + plex_st + "\"}"));
    assert(sent.back() == "state 1 42 12 1\n");

    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"wait-return\",\"generation\":1,\"detail\":\"42\"}"));
    assert(broker.is_native());

    // Ads request -> snapshot -> reply with filtered vidaaAdsClientID record.
    std::string ads_json = "{\"type\":\"APPMessage\",\"AppId\":\"42\",\"MsgType\":\"ads\",\"action\":\"getAdsParameters\",\"pingType\":3,\"sessionId\":\"sess-1\",\"msgCtx\":{\"funcAds\":\"getAdsParameters\",\"args\":{\"vidaaAppKey\":\"plex-key\"}}}";
    assert(broker.app_event_line("{\"callback\":\"event\",\"a\":\"" + hex_encode("browser") + "\",\"b\":\"" + hex_encode("launcher") + "\",\"c\":\"" + hex_encode(ads_json) + "\"}"));
    assert(sent.back() == "model-app-snapshot 1\n");
    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":1,\"revision\":12,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":false,\"currentHex\":\"" + plex_cur + "\",\"statusHex\":\"" + plex_st + "\"}"));
    assert(sent.back().compare(0, 18, "model-app-reply 1 ") == 0);
    assert(broker.handle_line("{\"stage\":\"native-app-replied\",\"generation\":1,\"sequence\":1,\"result\":0}"));

    // Physical Exit key down + up -> exit-snapshot -> exit-profile -> model-exit -> stoppedRoute -> return.
    assert(broker.app_event_line("{\"callback\":\"key\",\"a\":\"" + hex_encode("1") + "\",\"b\":\"" + hex_encode("61538") + "\",\"c\":\"" + hex_encode("174,62976,761") + "\"}"));
    assert(broker.app_event_line("{\"callback\":\"key\",\"a\":\"" + hex_encode("2") + "\",\"b\":\"" + hex_encode("61538") + "\",\"c\":\"" + hex_encode("174,62976,761") + "\"}"));
    assert(sent.back() == "model-exit-snapshot 1\n");

    fake_now += 5000;
    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":1,\"revision\":12,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":false,\"currentHex\":\"" + plex_cur + "\",\"statusHex\":\"" + plex_st + "\"}"));
    std::string last_src = hex_encode("{\"type\":\"lastsource\",\"sourceType\":\"launcher\",\"id\":\"206\",\"name\":\"launcher\"}");
    assert(broker.app_event_line("{\"callback\":\"exit-profile\",\"a\":\"" + last_src + "\",\"b\":\"" + hex_encode("HDMI1") + "\",\"c\":\"" + hex_encode("1") + "\"}"));
    assert(sent.back() == "model-exit 1 1700000005000\n");

    assert(broker.handle_line("{\"stage\":\"native-exit-submitted\",\"generation\":1,\"request\":77}"));
    std::string none_cur = hex_encode("{\"sessionId\":\"1700000005000\",\"sourceName\":\"None\"}");
    std::string stopped_st = hex_encode("{\"appId\":\"42\",\"appStatus\":\"stopped\"}");
    assert(broker.handle_line("{\"stage\":\"native-model-event\",\"revision\":13,\"kind\":2,\"request\":77,\"code\":0}"));
    assert(broker.handle_line("{\"stage\":\"native-model-event\",\"revision\":14,\"kind\":0,\"valueHex\":\"" + none_cur + "\"}"));
    assert(broker.handle_line("{\"stage\":\"native-model-event\",\"revision\":15,\"kind\":1,\"valueHex\":\"" + stopped_st + "\"}"));
    std::string stop_evt = hex_encode("{\"type\":\"AppStatus\",\"source\":\"browser\",\"status\":\"stopped\",\"subAppId\":\"42\",\"parentId\":\"206\",\"exitway\":\"exitByApm\"}");
    assert(broker.app_event_line("{\"callback\":\"event\",\"a\":\"" + hex_encode("browser") + "\",\"b\":\"" + hex_encode("launcher") + "\",\"c\":\"" + stop_evt + "\"}"));
    assert(sent.back() == "model-return-snapshot 1\n");

    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":1,\"revision\":15,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":true,\"currentHex\":\"" + none_cur + "\",\"statusHex\":\"" + stopped_st + "\"}"));
    assert(sent.back() == "model-return 1 15\n");
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"phase\",\"generation\":2,\"detail\":\"launcher\"}"));
    assert(!broker.is_native() && broker.return_sent());

    // 2) Generation 2: Native YouTube (3) -> learns "Youtube" statusId -> state-based 1000ms settle self-return + retry.
    fake_now += 5000;
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"prepare\",\"generation\":2,\"detail\":\"3\"}"));
    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":2,\"revision\":15,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":true,\"currentHex\":\"" + none_cur + "\",\"statusHex\":\"" + stopped_st + "\"}"));
    assert(sent.back() == "admit 2 1\n");
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"state\",\"generation\":2,\"detail\":\"3\"}"));
    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":2,\"revision\":15,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":true,\"currentHex\":\"" + none_cur + "\",\"statusHex\":\"" + stopped_st + "\"}"));
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"launch\",\"generation\":2,\"detail\":\"3\"}"));
    assert(sent.back() == "model-launch 2 1700000010000 -\n");
    assert(broker.handle_line("{\"stage\":\"native-model-submitted\",\"generation\":2,\"request\":88}"));

    std::string yt_cur = hex_encode("{\"sessionId\":\"1700000010000\",\"sourceName\":\"youtube\"}");
    std::string yt_st = hex_encode("{\"appId\":\"Youtube\",\"appStatus\":\"started\"}");
    assert(broker.handle_line("{\"stage\":\"native-model-event\",\"revision\":16,\"kind\":0,\"valueHex\":\"" + yt_cur + "\"}"));
    assert(broker.handle_line("{\"stage\":\"native-model-event\",\"revision\":17,\"kind\":1,\"valueHex\":\"" + yt_st + "\"}"));
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"state\",\"generation\":2,\"detail\":\"3\"}"));
    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":2,\"revision\":17,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":false,\"currentHex\":\"" + yt_cur + "\",\"statusHex\":\"" + yt_st + "\"}"));
    assert(sent.back() == "state 2 3 17 1\n");
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"wait-return\",\"generation\":2,\"detail\":\"3\"}"));

    // YouTube self-exits to resting dmp + paused -> arms 1000ms settle timer.
    std::string dmp_cur = hex_encode("{\"sessionId\":\"999\",\"sourceName\":\"dmp\"}");
    std::string yt_paused = hex_encode("{\"appId\":\"Youtube\",\"appStatus\":\"paused\"}");
    assert(broker.handle_line("{\"stage\":\"native-model-event\",\"revision\":18,\"kind\":0,\"valueHex\":\"" + dmp_cur + "\"}"));
    assert(broker.handle_line("{\"stage\":\"native-model-event\",\"revision\":19,\"kind\":1,\"valueHex\":\"" + yt_paused + "\"}"));
    assert(broker.settle_armed());
    broker.tick(fake_now + 500);
    assert(broker.settle_armed());  // Not settled yet.
    fake_now += 1100;
    broker.tick(fake_now);
    assert(sent.back() == "model-self-return-snapshot 2\n");

    // Simulate one transient race (idleAppsStopped=false) -> retry -> settle again -> commit.
    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":2,\"revision\":19,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":false,\"currentHex\":\"" + dmp_cur + "\",\"statusHex\":\"" + yt_paused + "\"}"));
    assert(broker.settle_armed());
    fake_now += 1100;
    broker.tick(fake_now);
    assert(sent.back() == "model-self-return-snapshot 2\n");
    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":2,\"revision\":19,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":true,\"currentHex\":\"" + dmp_cur + "\",\"statusHex\":\"" + yt_paused + "\"}"));
    assert(sent.back() == "model-self-return 2 19\n");
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"phase\",\"generation\":3,\"detail\":\"launcher\"}"));
    assert(!broker.is_native() && broker.return_sent());

    // 3) Source generation ignored cleanly, then Generation 3 catalog browser app (100 Disney+).
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"prepare\",\"generation\":3,\"detail\":\"source:HDMI1\"}"));
    assert(broker.handle_line("{\"stage\":\"native-model-event\",\"revision\":20,\"kind\":0,\"valueHex\":\"dead\"}"));
    assert(!broker.failed());
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"phase\",\"generation\":4,\"detail\":\"launcher\"}"));

    fake_now += 5000;
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"prepare\",\"generation\":4,\"detail\":\"100\"}"));
    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":4,\"revision\":21,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":true,\"currentHex\":\"" + dmp_cur + "\",\"statusHex\":\"" + yt_paused + "\"}"));
    assert(sent.back() == "admit 4 1\n");
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"state\",\"generation\":4,\"detail\":\"100\"}"));
    assert(broker.handle_line("{\"stage\":\"native-model-snapshot\",\"generation\":4,\"revision\":21,\"policy\":true,\"profileProvided\":true,\"idleAppsStopped\":true,\"currentHex\":\"" + dmp_cur + "\",\"statusHex\":\"" + yt_paused + "\"}"));
    assert(broker.handle_line("{\"stage\":\"session\",\"action\":\"launch\",\"generation\":4,\"detail\":\"100\"}"));
    assert(sent.back().find("model-launch 4 ") == 0);
    assert(sent.back().find(" 99 ") != std::string::npos);
    assert(sent.back().rfind(" 1\n") == sent.back().size() - 3);  // isGameApp == 1

    // 4) Fail-closed on revision regression.
    assert(!broker.handle_line("{\"stage\":\"native-model-event\",\"revision\":5,\"kind\":0,\"valueHex\":\"" + dmp_cur + "\"}"));
    assert(broker.failed());
    assert(sent.back() == "cancel\n");
}

int main(int argc, char** argv) {
    assert(argc == 2);
    std::string tmp = argv[1];
    test_sha256(tmp);
    test_decode_model_object();
    test_app_profile_and_catalog(tmp);
    test_broker_lifecycles(tmp);
    std::cout << "ALL_BROKER_TESTS_PASSED\n";
    return 0;
}
'''


class SupervisorBrokerTests(unittest.TestCase):
    def test_cpp_supervisor_components(self) -> None:
        with tempfile.TemporaryDirectory(prefix='alvidaa-sup-broker-') as td:
            src = Path(td) / 'harness.cpp'
            exe = Path(td) / 'harness'
            work = Path(td) / 'work'
            work.mkdir()
            src.write_text(CPP_HARNESS, encoding='utf-8')
            subprocess.run(
                ['g++', '-std=c++11', '-O2', '-Wall', '-Wextra', '-Werror',
                 '-I' + str(HERE), str(src), '-o', str(exe)],
                check=True,
                timeout=60,
            )
            res = subprocess.run([str(exe), str(work)], check=True, capture_output=True, text=True, timeout=30)
            self.assertIn('ALL_BROKER_TESTS_PASSED', res.stdout)


if __name__ == '__main__':
    unittest.main()
