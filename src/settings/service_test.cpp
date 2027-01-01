// The program itself, as the other services meet it: over D-Bus, and killed in the middle of its work.
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <map>
#include <set>
#include <thread>

#include "common/paths.hpp"
#include "common/settings.hpp"
#include "help_test.hpp"

using namespace ox;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace {
// MCP hears it in its own words, because every service refuses it all that changes something.
bool turned_away(const Answer& a) {
    return a.error == "That isn't for this program." ||
           a.error == "MCP can't do this. It's for the person who uses the radio.";
}

class Program {
public:
    explicit Program(const std::string& log = "") {
        posix_spawn_file_actions_t to;
        posix_spawn_file_actions_init(&to);
        if (!log.empty())
            posix_spawn_file_actions_addopen(&to, 2, log.c_str(), O_CREAT | O_WRONLY | O_APPEND, 0600);
        char name[] = "ox62-settings";
        char* arguments[] = {name, nullptr};
        if (posix_spawn(&pid_, OX62_SETTINGS, &to, nullptr, arguments, environ)) CHECK(false);
        posix_spawn_file_actions_destroy(&to);
    }
    ~Program() { end(SIGKILL); }
    int end(int signal) {
        if (!pid_) return 0;
        int status = 0;
        kill(pid_, signal);
        waitpid(pid_, &status, 0);
        pid_ = 0;
        return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    }

private:
    pid_t pid_ = 0;
};

// Runs the loop until it's true, or five seconds have gone.
template <class Fn>
bool until(Loop& loop, Fn fn) {
    const auto end = Clock::now() + std::chrono::seconds(5);
    while (!fn()) {
        if (Clock::now() > end) return false;
        sd_event_run(loop.raw(), 20'000);
    }
    return true;
}

bool answers(Client& c, const char* what) {
    for (int i = 0; i < 500; ++i) {
        if (c.wait(Door::look, what).ok) return true;
        std::this_thread::sleep_for(Millis(10));
    }
    return false;
}

void test_over_dbus() {
    const std::string log = test_folder("log") + "log";
    Loop loop;
    Bus bus(loop);
    Program program(log);
    Client settings(bus, "Settings"), logbook(bus, "Logbook");
    CHECK(answers(settings, "settings"));
    CHECK(answers(logbook, "contacts"));

    json last;
    int memories = 0, contacts = 0, heard = 0;
    settings.follow("settings", [&](const json& v) { last = v; });
    CHECK(until(loop, [&] { return last.is_object() && last.size() > 100; }));
    settings.follow("memories", [&](const json&) { ++memories; });
    logbook.follow("contacts", [&](const json&) { ++contacts; });
    logbook.follow("heard", [&](const json&) { ++heard; });
    CHECK(until(loop, [&] { return memories == 1 && contacts == 1 && heard == 1; }));

    CHECK(settings.wait(Door::change, "set", {{"radio.volume", 44}, {"me.call", "n0call"}}).ok);
    CHECK(until(loop, [&] { return last.size() == 2; }));
    CHECK_EQ(last, json({{"me.call", "N0CALL"}, {"radio.volume", 44}}));
    CHECK_EQ(settings.wait(Door::change, "set", {{"radio.volume", 400}}).error, "Volume goes from 0 to 100.");
    CHECK_EQ(settings.wait(Door::look, "settings").value["radio.volume"], json(44));

    // What lets the radio send more isn't changed from the web page.
    {
        Bus theirs(loop);
        Service web(theirs, "Web");
        web.start();
        Client from_web(theirs, "Settings");
        CHECK_EQ(from_web.wait(Door::change, "set", {{"web.transmit", "home"}}).error,
                 "Change this at the radio.");
        CHECK(from_web.wait(Door::change, "set", {{"radio.squelch", 7}}).ok);
        CHECK(from_web.wait(Door::change, "set", {{"morse.trainer", true}}).ok);
        CHECK_EQ(from_web.wait(Door::change, "set", {{"morse.trainer", false}}).error,
                 "Change this at the radio.");
    }
    // Nor when a page has pressed a button of Display's, which says so.
    CHECK_EQ(settings.wait(Door::change, "set", {{"web.transmit", "home"}, {"user", "ox62-web"}}).error,
             "Change this at the radio.");
    CHECK(settings.wait(Door::change, "set", {{"radio.squelch", 0}, {"user", "ox62-web"}}).ok);
    CHECK(settings.wait(Door::change, "set", {{"web.transmit", "home"}}).ok);

    // A password is only ever given to who asks for it at the Change door.
    const std::string word = "do not tell anyone";
    CHECK(settings.wait(Door::change, "set_secret", {{"name", "hotspot.password"}, {"value", word}}).ok);
    CHECK(!settings.wait(Door::change, "set_secret", {{"name", "hotspot.password"}, {"value", "\t" + word}})
               .ok);
    CHECK(!settings.wait(Door::change, "set", {{"hotspot.password", word}}).ok);
    CHECK_EQ(settings.wait(Door::change, "secret", {{"name", "hotspot.password"}}).value, json(word));
    CHECK(!settings.wait(Door::look, "secret", {{"name", "hotspot.password"}}).ok);
    CHECK_EQ(settings.wait(Door::look, "secrets").value["hotspot.password"], json(true));
    CHECK(settings.wait(Door::look, "settings").value.dump().find(word) == std::string::npos);

    // What a careless or hostile program may send.
    CHECK(!settings.wait(Door::change, "set", 5).ok);
    CHECK(!settings.wait(Door::change, "reset").ok);
    CHECK(!settings.wait(Door::change, "memory_move", {{"id", "x"}}).ok);
    CHECK(!settings.wait(Door::listen, "memory_add", json::array({1, 2})).ok);
    CHECK(!logbook.wait(Door::change, "contact_add", "x").ok);
    CHECK(!logbook.wait(Door::look, "contacts", {{"limit", "many"}}).ok);
    CHECK_EQ(logbook.wait(Door::listen, "heard_add", 5).value, json(0));

    CHECK(settings.wait(Door::listen, "memory_add", {{"hz", 14285000}, {"mode", "usb"}}).ok);
    CHECK(until(loop, [&] { return memories == 2; }));

    // Who you are is filled in, and the country follows once Stations is there.
    settings.wait(Door::change, "set", {{"me.ending", "/P"}, {"me.grid", "IO91WM"}});
    const auto added = logbook.wait(
        Door::change, "contact_add",
        {{"call", "DL0CALL"}, {"at", 1767182400}, {"hz", 14285000}, {"mode", "usb"}, {"gridsquare", "JO62"}});
    CHECK(added.ok);
    json c = logbook.wait(Door::look, "contact", added.value).value;
    CHECK_EQ(c["station_callsign"], json("N0CALL/P"));
    CHECK_EQ(c["my_gridsquare"], json("IO91WM"));
    CHECK_EQ(c["country"], json(""));
    CHECK(logbook
              .wait(Door::listen, "heard_add",
                    json::array({{{"call", "JA0CALL"}, {"hz", 14074000}, {"mode", "FT8"}, {"snr", -14}}}))
              .ok);
    CHECK(until(loop, [&] { return contacts == 2 && heard == 2; }));
    {
        Bus theirs(loop);  // or Settings would take us for Stations from here on
        Service stations(theirs, "Stations");
        int asked = 0;
        stations.look("country_of", [&](const json& args, const Caller&) {
            ++asked;
            CHECK_EQ(args["calls"], json({"DL0CALL", "JA0CALL"}));
            return json{{{"call", "DL0CALL"}, {"name", "Germany"}, {"iso", "DE"}},
                        {{"call", "JA0CALL"}, {"name", ""}}};
        });
        stations.start();
        CHECK(until(loop, [&] { return contacts == 3 && heard == 3; }));
        for (int i = 0; i < 10; ++i) sd_event_run(loop.raw(), 10'000);
        CHECK_EQ(asked, 1);  // and not for ever about the one it doesn't know
    }
    c = logbook.wait(Door::look, "contact", added.value).value;
    CHECK_EQ(c["country"], json("Germany"));

    // A backup, everything put back to the start, and the backup again.
    const auto file = settings.wait(Door::change, "export", {{"memories", true}, {"passwords", true}});
    CHECK(file.ok && fs::exists(file.value["file"].get<std::string>()));
    CHECK(logbook.wait(Door::change, "export").ok);
    CHECK(settings.wait(Door::change, "reset", {{"prefix", ""}}).ok);
    CHECK_EQ(settings.wait(Door::look, "settings").value["radio.volume"], json(30));
    CHECK_EQ(settings.wait(Door::look, "secrets").value["hotspot.password"], json(false));
    CHECK_EQ(settings.wait(Door::look, "memories").value.size(), size_t{1});
    CHECK(logbook.wait(Door::change, "contact_delete", added.value).ok);
    CHECK_EQ(logbook.wait(Door::change, "import").value["added"], json(1));
    CHECK(settings.wait(Door::change, "import").ok);
    CHECK_EQ(settings.wait(Door::look, "settings").value["radio.volume"], json(44));
    CHECK_EQ(settings.wait(Door::change, "secret", {{"name", "hotspot.password"}}).value, json(word));
    CHECK(!settings.wait(Door::change, "import").ok);  // the files, with the passwords in them, are gone
    // One that's no good goes as well.
    for (const char* name : {"settings.db", "logbook.db"}) {
        std::ofstream(paths::data(std::string("backup/") + name)) << word;
        Client& whose = name[0] == 's' ? settings : logbook;
        CHECK_EQ(whose.wait(Door::change, "import").error, "This file is damaged.");
        CHECK(!fs::exists(paths::data(std::string("backup/") + name)));
    }

    // Restored from the web page, what is only changed at the radio stays as it is. System says which it was.
    for (const bool at_radio : {false, true}) {
        settings.wait(Door::change, "set", {{"web.transmit", "home"}, {"transmit.watts", 3}});
        settings.wait(Door::change, "export", {{"memories", true}, {"passwords", false}});
        settings.wait(Door::change, "set", {{"web.transmit", "off"}, {"transmit.watts", 7}});
        CHECK(settings.wait(Door::change, "import", {{"at_radio", at_radio}}).ok);
        const json now = settings.wait(Door::look, "settings").value;
        CHECK_EQ(now["web.transmit"], json(at_radio ? "home" : "off"));
        CHECK_EQ(now["transmit.watts"], json(3));
    }

    // Where the radio was, with Xiegu's own bands in it, comes from Radio and nobody else.
    const json place = {{"vfo", "A"}, {"chip_bands", {1, 0, 1}}};
    for (const char* name : {"Radio", "Web"}) {
        Bus theirs(loop);
        Service one(theirs, name);
        one.start();
        Client from(theirs, "Settings");
        CHECK_EQ(from.wait(Door::change, "place", name == std::string("Radio") ? place : json::object()).ok,
                 name == std::string("Radio"));
        CHECK(!from.wait(Door::change, "keep", {{"name", "place"}, {"value", nullptr}}).ok);
        CHECK_EQ(settings.wait(Door::look, "place").value, place);
    }

    // Switching off saves what was changed a moment ago.
    CHECK(settings.wait(Door::change, "set", {{"radio.volume", 45}}).ok);
    CHECK_EQ(program.end(SIGTERM), 0);
    Program second(log);
    CHECK(answers(settings, "settings"));
    CHECK_EQ(settings.wait(Door::look, "settings").value["radio.volume"], json(45));

    second.end(SIGTERM);
    CHECK(contents(log).find("tell anyone") == std::string::npos);
    CHECK_EQ(static_cast<int>(fs::status(paths::data("settings.db")).permissions() & fs::perms::others_all),
             0);
}

// Every service tries to change every setting, and everything else at the Change door. What it may is written
// here a second time, so that a `by` in the list is never there by accident.
void test_who_may_change() {
    const std::map<std::string, std::set<std::string>> theirs = {
        // The FST button, and the tuner when it has found a match.
        {"Radio",
         {"radio.step_voice_hz", "radio.step_morse_hz", "radio.step_digital_hz", "radio.step_am_hz",
          "radio.step_airband_hz", "radio.step_fm_hz", "radio.step_fm_radio_hz", "radio.atu"}},
        // What a program on a computer can set with CI-V.
        {"Usb",
         {"radio.volume",
          "radio.rf_gain",
          "radio.squelch",
          "radio.nr",
          "radio.nr_strength",
          "radio.nb",
          "radio.nb_strength",
          "radio.notch",
          "radio.notch_hz",
          "radio.notch_kind",
          "radio.agc",
          "radio.pre",
          "radio.att",
          "radio.atu",
          "transmit.watts",
          "transmit.hand_mic_gain",
          "transmit.compression",
          "transmit.vox",
          "transmit.split",
          "transmit.xit_hz",
          "morse.wpm",
          "morse.tone_hz",
          "morse.break_in_ms",
          "sound.monitor",
          "display.brightness"}},
        // The passwords it logs in with. It gets further than the others, and then hears that this isn't the
        // way.
        {"Activity",
         {"logbook.clublog.token", "logbook.eqsl.password", "logbook.hamqth.password",
          "logbook.lotw.certificate", "logbook.lotw.password", "logbook.qrz.key"}},
    };
    Loop loop;
    Program program(test_folder("log") + "who");
    {
        Bus bus(loop);
        Client settings(bus, "Settings");
        CHECK(answers(settings, "settings"));
    }
    const List list(the_list());
    for (const std::string name : {"Radio", "Sound", "Stations", "Digital", "Morse", "Scanner", "Antenna",
                                   "Activity", "Usb", "Mcp", "Display", "Web", "System"}) {
        Bus bus(loop);
        Service pretend(bus, name);
        pretend.start();
        Client settings(bus, "Settings");
        const bool person = name == "Display" || name == "Web", system = name == "System";
        // D-Bus itself doesn't let MCP, Sound and Stations through at all. Here they may knock, and MCP
        // is turned away all the same.
        const auto may = [&](const char* action, const json& args, bool expected) {
            const bool got = !turned_away(settings.wait(Door::change, action, args));
            if (got != expected)
                check_that(false, (name + (got ? " may " : " may not ") + action + " " + args.dump()).c_str(),
                           __FILE__, __LINE__);
        };
        const auto own = theirs.find(name);
        for (const auto& [setting, entry] : list.all()) {
            const bool mine = own != theirs.end() && own->second.contains(setting);
            // Something it can't be, so that nothing changes.
            may("set", {{setting, nullptr}}, person || system || mine);
        }
        // One that isn't its own spoils all of them.
        const json all = {{"radio.atu", true}, {"radio.volume", 31}, {"me.name", "Someone"}};
        may("set", all, person || system);
        for (const char* secret : {"hotspot.password", "tunnel.key"}) {
            // The web page gets another answer, below.
            may("secret", {{"name", secret}}, system || person);
            may("set_secret", {{"name", secret}, {"value", "\t"}}, person || system);
        }
        const std::string user =
            name == "Activity" ? "online" : std::string(1, char(std::tolower(name[0]))) + name.substr(1);
        may("keep", {{"name", user}, {"value", 1}}, name != "Mcp");
        may("keep", {{"name", user + ".more"}, {"value", 1}}, name != "Mcp");
        for (const std::string& another :
             std::vector<std::string>{"somebody", "somebody." + user, user + "s"})
            may("keep", {{"name", another}, {"value", 1}}, system);
        may("place", json::object(), system || name == "Radio");
        for (const char* action : {"memory_change", "memory_delete", "memory_move"})
            may(action, {{"id", -1}}, person || system);
        for (const char* action : {"reset", "export", "import"}) may(action, json::object(), system);
        if (person) {
            // Display comes first and switches it on.
            const json change = {{"system.backup_passwords", name == "Display"}};
            CHECK_EQ(settings.wait(Door::change, "set", change).error,
                     name == "Web" ? "Change this at the radio." : "");
            // Nor does a page get to read a password, by itself or with Display's buttons.
            json ask = {{"name", "tunnel.key"}};
            if (name == "Display") ask["user"] = "ox62-web";
            CHECK_EQ(settings.wait(Door::change, "secret", ask).error, "Change this at the radio.");
        }
    }
    program.end(SIGTERM);
}

// Two damaged files: it starts all the same, and says so once Display is there. Display takes messages at its
// Change door only, so that MCP can't put words on the screen.
void test_damage_is_told() {
    for (const char* name : {"settings.db", "logbook.db"}) {
        for (const char* more : {"", "-wal", "-shm", ".yesterday"})
            fs::remove(paths::data(name + std::string(more)));
        std::ofstream(paths::data(name)) << std::string(5000, 'x');
    }
    Loop loop;
    Bus bus(loop);
    Program program(test_folder("log") + "damaged");
    Client settings(bus, "Settings");
    CHECK(answers(settings, "settings"));
    Service display(bus, "Display");
    std::vector<std::string> told;
    display.change("tell", [&](const json& args, const Caller&) {
        told.push_back(args.at("text"));
        return json();
    });
    display.start();
    CHECK(until(loop, [&] { return told.size() == 3; }));
    if (told.size() != 3) return;
    CHECK(told[0].starts_with("Your settings were"));
    CHECK_EQ(told[1], "RX only is on, to be safe.");
    CHECK(told[2].starts_with("Your Logbook was"));
}

// Which of the services may write in the logbook, and which may correct or delete.
void test_who_writes_in_the_log() {
    Loop loop;
    Bus bus(loop);
    Program program;
    Client me(bus, "Logbook"), settings(bus, "Settings");
    CHECK(answers(me, "contacts"));
    settings.wait(Door::change, "set", {{"logbook.lotw.on", true}, {"logbook.auto_sync", true}});
    const json contact = {
        {"call", "DL0CALL"}, {"qso_date", "20190503"}, {"time_on", "1431"}, {"freq", "20m"}, {"mode", "ssb"}};
    const int64_t id = me.wait(Door::change, "contact_add", contact).value["id"];
    const json heard = {{"call", "JA0CALL"}, {"hz", 14'074'000}, {"mode", "FT8"}, {"snr", -14}};
    me.wait(
        Door::change, "heard_write",
        {{"entries", {{{"call", "Silver Fox"}, {"hz", 27'205'000}, {"mode", "am"}, {"at", 1'700'000'000}}}}});
    const int64_t mine = me.wait(Door::look, "heard").value["heard"][0]["id"];

    struct Try {
        Door door;
        const char* what;
        json args;
        std::string who;  // of our own services, and none but these. Activity is one of Online's names
    } const tries[] = {
        {Door::change, "contact_add", {{"call", ""}}, "Display Web Digital Morse"},
        {Door::change, "contact_change", {{"id", id}, {"name", "Anna"}}, "Display Web"},
        {Door::change, "contact_delete", {{"id", 0}}, "Display Web"},
        {Door::change, "contacts_add", {{"contacts", {contact}}, {"only_check", true}}, "Display Web"},
        {Door::change, "heard_write", {{"entries", {contact}}, {"only_check", true}}, "Display Web"},
        {Door::change, "heard_change", {{"id", mine}, {"note", "Loud"}}, "Display Web"},
        {Door::change, "heard_delete", {{"id", 0}}, "Display Web"},
        {Door::change, "heard_clear", {{"only_count", true}}, "Web"},
        {Door::change, "send_older", {{"site", "nobody"}}, "Display Web"},
        {Door::change, "export_adif", json::object(), "Display Web"},
        {Door::change, "import_adif", {{"text", ""}}, "Display Web"},
        {Door::change, "upload_done", {{"site", "lotw"}, {"contacts", json::array()}}, "Online Activity"},
        {Door::change, "confirmed", {{"site", "lotw"}, {"contacts", json::array()}}, "Online Activity"},
        {Door::change, "export", json::object(), ""},  // only System
        {Door::change, "import", json::object(), ""},
        {Door::listen, "heard_add", json::array({heard}), "Digital Morse"},
    };
    for (const std::string name : {"Display", "Web", "Digital", "Morse", "Mcp", "Activity", "Online", "Usb",
                                   "Sound", "Radio", "Scanner"}) {
        Bus theirs(loop);
        Service them(theirs, name);
        them.start();
        Client client(theirs, "Logbook");
        for (const auto& t : tries)
            check_that(
                turned_away(client.wait(t.door, t.what, t.args)) == (t.who.find(name) == std::string::npos),
                (name + " " + t.what).c_str(), __FILE__, __LINE__);
    }
    CHECK_EQ(me.wait(Door::look, "contact", {{"id", id}}).value["name"], json("Anna"));

    // Morse and Digital may go on filling in what they've added themselves, and nobody else's.
    json anothers = {{"id", id}, {"name", "Otto"}};
    std::vector<json> theirs_too;
    for (const std::string name : {"Morse", "Digital"}) {
        Bus theirs(loop);
        Service them(theirs, name);
        them.start();
        Client client(theirs, "Logbook");
        CHECK_EQ(client.wait(Door::change, "contact_change", anothers).error, "That isn't for this program.");
        json own = contact;
        own["call"] = name == "Morse" ? "EA0CALL" : "F1CALL";
        own = client.wait(Door::change, "contact_add", own).value;
        own["name"] = name;
        CHECK(client.wait(Door::change, "contact_change", own).ok);
        CHECK_EQ(me.wait(Door::look, "contact", {{"id", own["id"]}}).value["name"], json(name));
        theirs_too.push_back(anothers = own);

        // The same station answers again ten seconds after the goodbye. Whoever types is asked for another
        // minute, as that is what gets typed twice.
        json next = {{"call", "DL0CALL"}, {"at", 1'750'000'020}, {"freq", "40m"}, {"mode", "ssb"}};
        CHECK(client.wait(Door::change, "contact_add", next).ok);
        next["at"] = 1'750'000'030;
        const Answer second = client.wait(Door::change, "contact_add", next);
        CHECK(second.ok);
        next["at"] = 1'750'000'040;
        CHECK_EQ(me.wait(Door::change, "contact_add", next).error, "That contact is saved already.");
        const json two = me.wait(Door::look, "contacts", {{"band", "40m"}}).value;
        CHECK_EQ(two["total"], json(2));
        for (const auto& one : two["contacts"]) me.wait(Door::change, "contact_delete", {{"id", one["id"]}});
    }
    for (const auto& own : theirs_too) me.wait(Door::change, "contact_delete", {{"id", own["id"]}});

    // Whoever looks at one contact is told when it's gone.
    json seen = 0;
    me.follow("contact", [&](const json& c) { seen = c; }, [id] { return json{{"id", id}}; });
    CHECK(until(loop, [&] { return seen.is_object(); }));
    CHECK_EQ(seen["sites"][0]["state"], json("waiting"));

    // It waits for the site that is on. With Auto sync off it doesn't go before Sync now, nor to one that's
    // off.
    const auto waiting = [&](const char* site, bool at_once) {
        return me.wait(Door::look, "uploads", {{"site", site}, {"now", at_once}}).value.size();
    };
    CHECK_EQ(waiting("lotw", false), size_t{0});
    CHECK_EQ(waiting("lotw", true), size_t{1});
    CHECK_EQ(waiting("qrz", true), size_t{0});
    settings.wait(Door::change, "set", {{"logbook.lotw.on", false}});
    CHECK_EQ(waiting("lotw", true), size_t{0});
    CHECK(me.wait(Door::change, "contact_delete", {{"id", id}}).ok);
    CHECK(until(loop, [&] { return seen.is_null(); }));
}

// Yesterday it could send. Since then you turned RX only on, and then the file was damaged.
void test_rx_only_after_a_repair() {
    const std::string path = paths::data("settings.db");
    for (const char* more : {"", "-wal", "-shm", ".yesterday"}) fs::remove(path + std::string(more));
    Loop loop;
    Bus bus(loop);
    Client settings(bus, "Settings");
    {
        Program program;
        CHECK(answers(settings, "settings"));
        CHECK(settings.wait(Door::change, "set", {{"transmit.rx_only", false}, {"radio.volume", 47}}).ok);
        CHECK_EQ(program.end(SIGTERM), 0);
    }
    fs::copy_file(path, path + ".yesterday");
    std::ofstream(path) << std::string(5000, 'x');
    const std::string log = test_folder("log") + "repair";
    for (const char* start : {"repaired", "the next one"}) {
        Program program(log);
        CHECK(answers(settings, "settings"));
        const json now = settings.wait(Door::look, "settings").value;
        CHECK_EQ(now["radio.volume"], json(47));
        check_that(now["transmit.rx_only"] == true, start, __FILE__, __LINE__);
        CHECK_EQ(program.end(SIGTERM), 0);
    }
}

// Killed again and again in the middle of writing. What it had said yes to more than a second before has to
// be there afterwards, and a contact or a memory whenever it had said yes at all.
void test_killed_while_writing() {
    const std::string number = "transverter.2.shift_hz";  // has room to count up
    std::vector<std::pair<Clock::time_point, int64_t>> agreed;
    Clock::time_point killed;
    int64_t n = 0, contacts = 0, memories = 0;
    for (int round = 0; round < 8; ++round) {
        Loop loop;
        Bus bus(loop);
        Program program;
        Client settings(bus, "Settings"), logbook(bus, "Logbook");
        if (!check_that(answers(settings, "settings") && answers(logbook, "contacts"), "it starts again",
                        __FILE__, __LINE__))
            return;
        for (const char* name : {"settings.db", "logbook.db"})
            CHECK(!fs::exists(paths::data(name) + ".broken"));

        const int64_t kept = settings.wait(Door::look, "settings").value[number];
        int64_t expected = 0;
        for (const auto& [when, value] : agreed)
            if (killed - when > std::chrono::seconds(1)) expected = value;
        CHECK(kept >= expected && kept <= n);
        // One more may have been written whose yes never arrived.
        const int64_t in_log = logbook.wait(Door::look, "contacts").value["total"];
        CHECK(in_log == contacts || in_log == contacts + 1);
        contacts = in_log;
        const auto in_memories = static_cast<int64_t>(settings.wait(Door::look, "memories").value.size());
        CHECK(in_memories == memories || in_memories == memories + 1);
        memories = in_memories;

        agreed.clear();
        // However slow this computer is, there has to be enough to lose.
        std::atomic<int> done = 0;
        std::atomic<bool> stopped = false;
        std::thread killer([&] {
            std::this_thread::sleep_for(Millis(1300 + 137 * round));
            while (done < 60 && !stopped) std::this_thread::sleep_for(Millis(3));
            killed = Clock::now();
            program.end(SIGKILL);
        });
        while (true) {
            if (!settings.wait(Door::change, "set", {{number, ++n}}).ok) break;
            agreed.emplace_back(Clock::now(), n);
            ++done;
            if (n % 7 == 0) {
                const json contact = {
                    {"call", "N0CALL"}, {"at", 1'000'000 + n * 60}, {"hz", 14'285'000}, {"mode", "cw"}};
                if (!logbook.wait(Door::change, "contact_add", contact).ok) break;
                ++contacts;
            }
            if (n % 50 == 0 && memories < 90) {
                if (!settings.wait(Door::listen, "memory_add", {{"hz", 7'000'000 + n}, {"mode", "lsb"}}).ok)
                    break;
                ++memories;
            }
        }
        stopped = true;
        killer.join();
        CHECK(agreed.size() >= 60);
    }
    std::printf("Killed 8 times: %lld changes, %lld contacts, %lld memories\n", static_cast<long long>(n),
                static_cast<long long>(contacts), static_cast<long long>(memories));
}
// Other settings may be lost when it crashes within a second. Not whether the radio can send.
void test_rx_only_is_kept_at_once() {
    const json shut = {{"transmit.rx_only", true}, {"web.transmit", "off"}};
    const json open = {{"transmit.rx_only", false}, {"web.transmit", "home"}};
    for (const json& change : {open, shut, open}) {
        Loop loop;
        Bus bus(loop);
        Client settings(bus, "Settings");
        for (const bool again : {false, true}) {
            Program program;
            if (!CHECK(answers(settings, "settings"))) return;
            const json now = settings.wait(Door::look, "settings").value;
            for (const auto& [name, value] : change.items())
                if (again) CHECK_EQ(now[name], value);
            if (!again) CHECK(settings.wait(Door::change, "set", change).ok);
            program.end(SIGKILL);
            CHECK(until(loop, [&] { return !settings.wait(Door::look, "settings").ok; }));
        }
    }
}
// That the radio stays shut is kept in a file of its own. When that one can't be written a person hears of
// it.
void test_rx_only_that_cannot_be_kept() {
    const std::string file = paths::data("rx-only");
    fs::remove(file);
    Loop loop;
    Bus bus(loop);
    Program program;
    Client settings(bus, "Settings");
    if (!CHECK(answers(settings, "settings"))) return;
    Service display(bus, "Display");
    std::vector<std::string> told;
    display.change("tell", [&](const json& args, const Caller&) {
        told.push_back(args.at("text"));
        return json();
    });
    display.start();
    CHECK(settings.wait(Door::change, "set", {{"transmit.rx_only", false}}).ok);
    fs::create_symlink("/nowhere/at/all", file);
    CHECK(settings.wait(Door::change, "set", {{"transmit.rx_only", true}}).ok);
    CHECK(until(loop, [&] { return !told.empty(); }));
    if (!told.empty()) CHECK_EQ(told[0], "Your settings aren't being saved. The card may be full.");
    fs::remove(file);
    CHECK(settings.wait(Door::change, "set", {{"transmit.rx_only", false}}).ok);
}
// Older settings come back after some damage, and when a person goes back to the version before. But a radio
// that was made safe since then stays that way, and after damage nobody can know, so it's made safe.
void test_rx_only_outlives_older_settings() {
    const std::string file = paths::data("settings.db"), older = file + ".older";
    Loop loop;
    Bus bus(loop);
    Client settings(bus, "Settings");
    const auto with_the_radio_on = [&](const std::function<void()>& fn) {
        Program program;
        if (CHECK(answers(settings, "settings"))) fn();
        program.end(SIGTERM);
        CHECK(until(loop, [&] { return !settings.wait(Door::look, "settings").ok; }));
    };
    const auto set = [&](const json& values) { CHECK(settings.wait(Door::change, "set", values).ok); };
    const auto older_ones_come = [&](bool damaged) {
        for (const char* end : {"-wal", "-shm"}) fs::remove(file + end);
        fs::copy_file(older, damaged ? file + ".yesterday" : file, fs::copy_options::overwrite_existing);
        if (damaged) std::ofstream(file) << "not a database";
    };
    with_the_radio_on([&] { set({{"transmit.rx_only", false}, {"radio.volume", 41}}); });
    fs::copy_file(file, older);
    for (const bool shut : {true, false})
        for (const bool damaged : {true, false}) {
            with_the_radio_on([&] { set({{"transmit.rx_only", shut}, {"radio.volume", 63}}); });
            older_ones_come(damaged);
            with_the_radio_on([&] {
                const json now = settings.wait(Door::look, "settings").value;
                CHECK_EQ(now["radio.volume"], json(41));
                CHECK_EQ(now["transmit.rx_only"], json(shut || damaged));
            });
        }
    fs::remove(older);
}
// The trainer is off again after switching off. But not because only this program had to start again: a hand
// may still be on the key, which would transmit from one moment to the next.
void test_until_switched_off() {
    const json practice = {{"morse.trainer", true}, {"transmit.xit_hz", 400}};
    Loop loop;
    Bus bus(loop);
    Client settings(bus, "Settings");
    const auto is_on = [&] {
        CHECK(answers(settings, "settings"));
        const json now = settings.wait(Door::look, "settings").value;
        CHECK_EQ(now["transmit.xit_hz"], json(now["morse.trainer"] == true ? 400 : 0));
        return now["morse.trainer"] == true;
    };
    {
        Program program;
        CHECK(!is_on());
        CHECK(settings.wait(Door::change, "set", practice).ok);
        program.end(SIGKILL);
        CHECK(until(loop, [&] { return !settings.wait(Door::look, "settings").ok; }));
    }
    for (const int way : {SIGTERM, SIGKILL}) {
        Program program;
        CHECK(is_on());
        program.end(way);
        CHECK(until(loop, [&] { return !settings.wait(Door::look, "settings").ok; }));
    }
    // Every service can make files in the shared folder, MCP too. One from there would be believed.
    for (const auto& file : fs::directory_iterator(fs::path(paths::run("x")).parent_path()))
        CHECK_EQ(file.path().filename().string(), "settings");
    fs::remove_all(fs::path(paths::run("x")).parent_path());  // what switching off does
    Program program;
    CHECK(!is_on());
}
}  // namespace

int main() {
    fs::create_directories(fs::path(paths::share("settings.json")).parent_path());
    fs::copy_file(OX62_LIST, paths::share("settings.json"));
    test_over_dbus();
    fs::remove_all(fs::path(paths::data("settings.db")).parent_path());
    test_who_may_change();
    fs::remove_all(fs::path(paths::data("settings.db")).parent_path());
    test_killed_while_writing();
    test_rx_only_is_kept_at_once();
    test_rx_only_that_cannot_be_kept();
    test_rx_only_outlives_older_settings();
    test_until_switched_off();
    test_damage_is_told();
    test_rx_only_after_a_repair();
    test_who_writes_in_the_log();
    return checks_failed();
}
