// The rest of what keeps a radio well: resets, fault reports, SSH, the tunnel, the sleep timer, and how full
// and warm it is.
#include <sys/stat.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "../faults.hpp"
#include "../files.hpp"
#include "../health.hpp"
#include "../kept.hpp"
#include "../privacy.hpp"
#include "../reset.hpp"
#include "../sleep.hpp"
#include "../ssh.hpp"
#include "../tunnel.hpp"
#include "check.hpp"
#include "common/paths.hpp"
#include "fake_others.hpp"
#include "radio.hpp"

using namespace ox;
using namespace ox::system;
namespace fs = std::filesystem;

namespace {
void put(const std::string& path, const std::string& text = "x") {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path) << text;
}

struct World {
    Loop loop;
    Bus theirs{loop}, ours{loop};
    FakeRadio radio;
    FakeSystemd systemd{theirs};
    Settings settings{ours};
    Client keeper{ours, "Settings"};
    Units units{ours};
    Screen screen{ours};
    explicit World(const json& start = json::object(), const json& secrets = json::object())
        : radio(theirs, start) {
        radio.secrets = secrets;
    }
};

// ---- Reset

const char* const goes[] = {"/var/lib/NetworkManager/system-connections/home.nmconnection",
                            "/var/lib/bluetooth/00:11/info", "/var/lib/system-copies/settings-A.db",
                            "/var/lib/system-copies/settings-B.db"};
const char* const our_goes[] = {"web/devices.json",       "mcp/keys.json",         "messages/1.wav",
                                "backup/settings.db",     "settings.db.yesterday", "settings.db.broken",
                                "settings.db.broken-wal", "system/private-words"};
const char* const our_stays[] = {"settings.db", "logbook.db", "logbook.db.yesterday", "recordings/a.wav",
                                 "backups/a.backup"};

void fill() {
    for (const char* f : goes) put(place(f));
    for (const char* f : our_goes) put(paths::data(f));
    for (const char* f : our_stays) put(paths::data(f));
    put(place("/var/lib/system-copies/last"), "A");
    put(place("/var/lib/rauc/central.raucs"));
    put(paths::data("system/kept.json"),
        R"({"versions":{"A":"1.0.0"},"zone":"Europe/London","brought_back":"1 May"})");
}

void nothing_without_asking() {
    fill();
    reset_files();
    put(place("/var/lib/system-copies/reset"), "nonsense");
    reset_files();
    for (const char* f : goes) CHECK(fs::exists(place(f)));
    for (const char* f : our_goes) CHECK(fs::exists(paths::data(f)));
}

void settings_only() {
    fill();
    ask_for_reset(false);
    CHECK(fs::exists(place(goes[0])) && !settings_to_reset());  // not before the restart
    reset_files();
    for (const char* f : goes) CHECK(!fs::exists(place(f)));
    for (const char* f : our_goes) CHECK(!fs::exists(paths::data(f)));
    for (const char* f : our_stays) CHECK(fs::exists(paths::data(f)));
    CHECK(fs::exists(place("/var/lib/rauc/central.raucs")) &&
          fs::exists(place("/var/lib/system-copies/last")));
    const Kept kept;
    CHECK_EQ(kept.get("versions").dump(), R"({"A":"1.0.0"})");
    CHECK(kept.get("zone").is_null());
    // It isn't done until Settings has done its part, however often the power goes.
    CHECK(settings_to_reset());
    put(paths::data("web/devices.json"));
    reset_files();
    CHECK(settings_to_reset() && fs::exists(paths::data("web/devices.json")));
    settings_are_reset();
    CHECK(!settings_to_reset());
}

void everything() {
    fill();
    put(place("/var/lib/ssh/host-key"));
    put(place("/var/lib/home/ox62/listen.sh"));
    ask_for_reset(true);
    // The power went halfway the first time.
    fs::remove(paths::data("settings.db"));
    fs::remove(place(goes[0]));
    reset_files();
    for (const char* f : goes) CHECK(!fs::exists(place(f)));
    for (const char* f : our_goes) CHECK(!fs::exists(paths::data(f)));
    for (const char* f : our_stays) CHECK(!fs::exists(paths::data(f)));
    CHECK(!fs::exists(place("/var/lib/ssh/host-key")));
    CHECK(!fs::exists(place("/var/lib/home/ox62/listen.sh")));
    CHECK(fs::exists(place("/var/lib/rauc/central.raucs")));
    CHECK_EQ(Kept().get("versions").dump(), R"({"A":"1.0.0"})");
    CHECK(!settings_to_reset() && !fs::exists(place("/var/lib/system-copies/reset")));
}

// ---- Fault reports

void words_that_go() {
    const std::vector<std::string> words = {"N0CALL", "IO91WM", "Al", "pass\"word", "correct horse", "", "x"};
    const auto cleaned = [&](const std::string& text) { return without_words(text, words); };
    CHECK_EQ(cleaned("DE n0call K"), "DE [removed] K");
    CHECK_EQ(cleaned("CQ N0CALL/P IO91 io91wm IO91WM12"), "CQ [removed]/P [removed] [removed] [removed]12");
    CHECK_EQ(cleaned("Al said Also, al."), "[removed] said Also, [removed].");
    CHECK_EQ(cleaned(R"({"psk":"pass\"word"} pass"word)"), R"({"psk":"[removed]"} [removed])");
    CHECK_EQ(cleaned("correct horsecorrect horse"), "[removed][removed]");
    CHECK_EQ(cleaned("x marks"), "x marks");
    CHECK_EQ(cleaned(""), "");
    CHECK_EQ(without_words("secret secrets", {"secret", "secrets"}), "[removed] [removed]");
    CHECK_EQ(without_words("[removed]", {"moved"}), "[re[removed]]");
}

void what_is_private() {
    put(place("/var/lib/NetworkManager/system-connections/home.nmconnection"),
        "[connection]\nid=Home\ntype=wifi\n[wifi]\nssid=Home Net\n[wifi-security]\npsk=correct horse\n");
    fs::create_directories(place("/run"));
    World w({{"me.call", "N0CALL"}, {"me.grid", "IO91WM"}, {"me.name", "Al"}, {"radio.agc", "slow"}},
            {{"tunnel.key", "eyJh"}, {"hotspot.password", "staple"}});
    // On the card, so that a crash in the first second of the next start has its log too.
    const std::string file = paths::data("system/private-words"), last_time = R"(["from before"])";
    put(file, last_time);
    Privacy privacy(w.settings, w.keeper);
    const auto all_there = [&] {
        const std::string all = read_file(file);
        const bool there =
            std::ranges::all_of(std::vector<std::string>{"N0CALL", "IO91WM", "\"Al\"", "eyJh", "staple",
                                                         "Home Net", "correct horse"},
                                [&](const std::string& word) { return all.find(word) != std::string::npos; });
        // A crash can come at any moment, so there's never half a list.
        CHECK(there || all == last_time);
        return there;
    };
    CHECK(until(w.loop, all_there));
    CHECK(read_file(file).find("slow") == std::string::npos);
    struct stat s {};
    CHECK(stat(file.c_str(), &s) == 0 && (s.st_mode & 0777) == 0600);
}

void reports() {
    fs::create_directories(place("/run"));
    World w;
    int changes = 0;
    Faults faults(w.loop, w.screen, [&] { ++changes; });
    CHECK(faults.list().empty());
    // Nobody has said yet what is private, so the log can't be shown.
    setenv("MONITOR_SERVICE_RESULT", "signal", 1);
    setenv("MONITOR_EXIT_STATUS", "SEGV", 1);
    CHECK_EQ(report_fault("ox62-morse"), 0);
    CHECK(until(w.loop, [&] { return faults.list().size() == 1; }));
    json r = faults.list()[0];
    CHECK_EQ(r["part"].get<std::string>(), "Morse");
    CHECK_EQ(r["why"].get<std::string>(), "It crashed (SEGV)");
    CHECK(std::abs(r["time"].get<double>() - double(time(nullptr))) < 5);
    CHECK(faults.text(r["id"]).find("its log isn't here") != std::string::npos);
    CHECK(until(w.loop, [&] { return w.radio.told("Morse stopped and has restarted."); }));
    CHECK_EQ(changes, 1);
    for (const char* bad : {"", "../../../etc/shadow", "x"}) try {
            (void)faults.text(bad);
            CHECK(false);
        } catch (const Refused&) {
        }
    CHECK_EQ(report_fault("../../x"), 1);
    CHECK_EQ(report_fault(""), 1);
    keep_private_words({"N0CALL"});
    CHECK_EQ(report_fault("ox62-radio"), 0);
    CHECK(until(w.loop, [&] { return faults.list().size() == 2; }));
    CHECK(faults.text(faults.list()[0]["id"]).find("its log isn't here") == std::string::npos);

    // Ten stay, and not more than fits in 5 MB.
    for (int i = 10; i < 25; ++i)
        put(paths::data("faults/2026-01-01-0000" + std::to_string(i) + "-ox62-web.txt"),
            "Part: The web page\n");
    report_fault("ox62-usb");
    CHECK(until(w.loop, [&] { return faults.list().size() == 10; }));
    CHECK_EQ(faults.list()[9]["id"].get<std::string>(), "2026-01-01-000018-ox62-web");
    put(paths::data("faults/2999-01-01-000000-ox62-web.txt"), std::string(6'000'000, 'x'));
    report_fault("ox62-usb");
    CHECK(until(w.loop, [&] { return faults.list().empty(); }));
}

void reports_by_hand() {
    fs::create_directories(place("/run"));
    World w;
    Faults faults(w.loop, w.screen, [] {});
    keep_private_words({"N0CALL", "Garden"});
    for (const char* unit : {"ox62-web", "ox62-radio"}) report_fault(unit);
    const std::string many(199, 'x');
    const std::vector<std::pair<std::string, std::string>> notes{
        {"", "No note"},
        {"no\nsound", "no sound"},
        {"one", "one"},
        {"N0CALL on GARDEN, 192.168.1.50:80 at 10:20:30, version 1.0.8, 00:11:22:aa:BB:cc, fe80::1.",
         "[removed] on [removed], [address]:80 at 10:20:30, version 1.0.8, [address], [address]."},
        {many + "\u00e4\u00e4", many}};
    for (const auto& [note, why] : notes) {
        const std::string id = faults.save(note);
        CHECK(until(w.loop, [&] { return !faults.list().empty() && faults.list()[0]["id"] == id; }));
        const json r = faults.list()[0];
        CHECK_EQ(r["part"], json("Saved by hand"));
        CHECK_EQ(r["why"], json(why));
        CHECK(!r["time"].is_null());
        wait(w.loop, Millis(1100));  // their names are the second they were made in
    }
    // The newest three, and none of them took the place of a crash.
    int by_hand = 0;
    for (const json& r : faults.list()) by_hand += r["part"] == "Saved by hand";
    CHECK_EQ(by_hand, 3);
    CHECK_EQ(faults.list().size(), 5u);
    CHECK(!w.radio.told("Saved by hand stopped and has restarted."));
}

void a_log_with_two_starts() {
    CHECK_EQ(as_text({}), "Nothing was written.\n");
    CHECK_EQ(as_text({{"b", 2.5, 1798675260, "ox62-radio", "hello"},
                      {"b", 1, 1798675258, "kernel", "first"},
                      {"a", 700.25, 1798675200, "ox62-sound", "last word"}}),
             "     1.000 kernel: first\n     2.500 ox62-radio: hello\n"
             "\nBefore that, until 2026-12-31 00:00:00 UTC:\n   700.250 ox62-sound: last word\n");
}

// ---- SSH and the tunnel

void ssh() {
    World w;
    int changes = 0;
    Ssh ssh(w.units, w.screen, [&] { ++changes; });
    const auto refused = [](auto what) {
        try {
            what();
        } catch (const Refused& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    CHECK_EQ(refused([&] { ssh.turn(true, ""); }), "Join a network first.");
    CHECK_EQ(refused([&] { ssh.let_root_in(true, "192.168.1.50"); }), "Turn SSH on first.");
    CHECK_EQ(refused([&] { ssh.show("192.168.1.50"); }), "Turn SSH on first.");
    CHECK(!fs::exists(place("/run/ssh-root")));

    put(place("/run/ssh/password"), "h7Km-p3Wt-x9Rd\n");
    ssh.turn(true, "192.168.1.50");
    CHECK(until(w.loop, [&] { return !w.radio.codes.empty(); }));
    CHECK_EQ(w.radio.codes[0]["code"].get<std::string>(), "h7Km-p3Wt-x9Rd");
    CHECK_EQ(w.radio.codes[0]["name"].get<std::string>(), "ox62@192.168.1.50");
    CHECK(ssh.on() && !ssh.root() && w.radio.codes[0]["root"] == false);

    ssh.let_root_in(true, "192.168.1.50");
    CHECK(until(w.loop, [&] { return w.radio.codes.size() == 2; }));
    CHECK_EQ(w.systemd.log.back(), "restart dropbear.service");
    CHECK(ssh.root() && fs::exists(place("/run/ssh-root")) && w.radio.codes[1]["root"] == true);
    ssh.show("192.168.1.50");
    CHECK(until(w.loop, [&] { return w.radio.codes.size() == 3; }));
    CHECK_EQ(w.radio.codes[2], w.radio.codes[1]);

    // Off takes root with it.
    ssh.turn(false, "");
    CHECK(!ssh.root() && !fs::exists(place("/run/ssh-root")));
    CHECK(until(w.loop, [&] { return w.radio.codes.size() == 4; }));
    CHECK_EQ(w.radio.codes[3]["seconds"].get<int>(), 0);
    CHECK(until(w.loop, [&] { return w.systemd.log.back() == "stop dropbear.service"; }));

    w.systemd.works = [](const std::string& entry) { return !entry.starts_with("start"); };
    ssh.turn(true, "192.168.1.50");
    CHECK(until(w.loop, [&] { return w.radio.told("SSH couldn't be started."); }));
    CHECK(!ssh.on());
}

void tunnel() {
    World w({{"tunnel.on", false}}, {{"tunnel.key", "eyJh"}});
    Tunnel tunnel(w.settings, w.keeper, w.units);
    wait(w.loop, Millis(50));
    CHECK(w.systemd.log.empty() && !fs::exists(place("/run/tunnel-key")));
    fs::create_directories(place("/run"));
    w.radio.set({{"tunnel.on", true}});
    CHECK(until(w.loop, [&] { return !w.systemd.log.empty(); }));
    CHECK_EQ(w.systemd.log.back(), "restart tunnel.service");
    CHECK_EQ(read_file(place("/run/tunnel-key")), "eyJh\n");
    struct stat s {};
    CHECK(stat(place("/run/tunnel-key").c_str(), &s) == 0 && (s.st_mode & 0777) == 0600);
    // Another key, and then none.
    w.radio.secrets["tunnel.key"] = "other";
    w.radio.settings_service.changed("secrets");
    CHECK(until(w.loop, [&] { return w.systemd.log.size() == 2; }));
    CHECK_EQ(read_file(place("/run/tunnel-key")), "other\n");
    w.radio.set({{"tunnel.on", false}});
    CHECK(until(w.loop, [&] { return w.systemd.log.size() == 3; }));
    CHECK_EQ(w.systemd.log.back(), "stop tunnel.service");
    CHECK(!fs::exists(place("/run/tunnel-key")));
    // A key that can't be put there is no reason for System to end.
    fs::create_directories(place("/run/tunnel-key/x"));
    w.radio.set({{"tunnel.on", true}});
    wait(w.loop, Millis(300));
    CHECK_EQ(w.systemd.log.size(), 3u);
}

// ---- Sleep, and how it's doing

void sleep_timer() {
    World w({{"system.sleep_min", 0}});
    bool sending = false;
    int off = 0;
    SleepTimer timer(
        w.loop, w.settings, w.screen, [&] { return sending; }, [] {}, [&] { ++off; }, Millis(120));
    wait(w.loop, Millis(100));
    CHECK(timer.status()["off_at"].is_null());
    w.radio.set({{"system.sleep_min", 2}});
    wait(w.loop, Millis(60));
    CHECK(timer.status()["off_at"].is_number() && w.radio.tells.empty());
    timer.stay_on();  // a button long before the end changes nothing
    CHECK(until(w.loop, [&] { return !w.radio.tells.empty(); }));
    CHECK(timer.status()["last_minute"] == true);
    CHECK(w.radio.told("Switching off in 1 minute. Press any button to stay on."));
    timer.stay_on();
    CHECK(until(w.loop, [&] { return timer.status()["off_at"].is_null(); }));
    wait(w.loop, Millis(200));
    CHECK_EQ(off, 0);
    CHECK(w.radio.settings["system.sleep_min"] == 0);

    sending = true;
    w.radio.set({{"system.sleep_min", 1}});
    wait(w.loop, Millis(300));
    CHECK_EQ(off, 0);
    sending = false;
    CHECK(until(w.loop, [&] { return off == 1; }));
}

// It can't be switched off while the radio chip's firmware is being written, so the timer waits for that.
void sleep_has_to_wait() {
    World w({{"system.sleep_min", 1}});
    int asked = 0;
    const auto off = [&] {
        if (++asked < 3) throw Refused("The radio firmware is being written.");
    };
    SleepTimer timer(w.loop, w.settings, w.screen, [] { return false; }, [] {}, off, Millis(120));
    CHECK(until(w.loop, [&] { return asked == 3; }));
    wait(w.loop, Millis(100));
    CHECK_EQ(asked, 3);
}

void health() {
    CHECK(temperature()["celsius"].is_null());
    put(place("/sys/class/thermal/thermal_zone0/temp"), "48912\n");
    CHECK_EQ(temperature()["celsius"].get<int>(), 49);
    put(paths::data("recordings/a.wav"), std::string(1000, 'x'));
    put(paths::data("recordings/b.png"), std::string(200, 'x'));
    put(paths::data("backups/b.backup"), std::string(30, 'x'));
    const json c = card();
    CHECK_EQ(c["recordings_bytes"].get<int>(), 1000);
    CHECK_EQ(c["pictures_bytes"].get<int>(), 200);
    CHECK_EQ(c["backups_bytes"].get<int>(), 30);
    CHECK_EQ(c["lists_bytes"].get<int>(), 0);
    CHECK(c["free_bytes"] > 0 && c["total_bytes"] >= c["free_bytes"]);
    CHECK_EQ(versions()["ox62"].get<std::string>(), OX62_VERSION);
}
}  // namespace

int main() {
    for (const auto test :
         {nothing_without_asking, settings_only, everything, words_that_go, what_is_private, reports,
          reports_by_hand, a_log_with_two_starts, ssh, tunnel, sleep_timer, sleep_has_to_wait, health}) {
        new_root();
        test();
    }
    return checks_failed();
}
