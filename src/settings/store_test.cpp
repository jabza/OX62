// settings.db: what survives, what is refused, and what never gets out.
#include <signal.h>
#include <sqlite3.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include <limits>

#include "help_test.hpp"

using namespace ox;
namespace fs = std::filesystem;

namespace {
const List& list() {
    static const List all(the_list());
    return all;
}

struct Opened {
    std::string trouble;
    std::unique_ptr<Store> store;
    explicit Opened(const std::string& path) {
        store = std::make_unique<Store>(list(),
                                        open_or_repair(path, settings_layout, "Your settings were", trouble));
    }
    Store* operator->() { return store.get(); }
};

void sql(const std::string& path, const std::string& text) {
    sqlite3* db = nullptr;
    sqlite3_open(path.c_str(), &db);
    char* error = nullptr;
    if (sqlite3_exec(db, text.c_str(), nullptr, nullptr, &error) != SQLITE_OK) CHECK_EQ(error, "");
    sqlite3_close(db);
}

void test_set_and_reset() {
    const std::string path = test_folder("set") + "settings.db";
    {
        Opened s(path);
        CHECK_EQ(s.trouble, "");
        CHECK_EQ(s->settings().at("radio.volume"), json(30));
        // Only what is really different is told.
        CHECK_EQ(s->set({{"radio.volume", 41}, {"radio.agc", s->settings().at("radio.agc")}}, true),
                 json({{"radio.volume", 41}}));
        CHECK_EQ(s->set({{"radio.volume", 41}}, true), json::object());
        // All or none.
        CHECK(!refusal([&] { s->set({{"radio.volume", 50}, {"radio.squelch", -1}}, true); }).empty());
        CHECK(!refusal([&] { s->set({{"radio.volume", 50}, {"no.such", 1}}, true); }).empty());
        CHECK(!refusal([&] { s->set(json::array({1}), true); }).empty());
        CHECK_EQ(s->settings().at("radio.volume"), json(41));
        // Forgotten when it starts again, so the radio never begins by sending somewhere else.
        s->set({{"transmit.split", true}, {"display.brightness", 35}}, true);
        s->save();
        CHECK(!s->unsaved());
    }
    {
        Opened s(path);
        CHECK_EQ(s->settings().at("radio.volume"), json(41));
        CHECK_EQ(s->settings().at("display.brightness"), json(35));
        CHECK_EQ(s->settings().at("transmit.split"), json(false));
        CHECK_EQ(s->reset("display.", true),
                 json({{"display.brightness", list().at("display.brightness")["start"]}}));
        CHECK_EQ(s->settings().at("radio.volume"), json(41));
        s->save();
    }
    Opened s(path);
    CHECK_EQ(s->settings().at("display.brightness"), list().at("display.brightness")["start"]);
}

void test_only_at_the_radio() {
    Opened s(test_folder("web") + "settings.db");
    const std::string no = "Change this at the radio.";
    CHECK_EQ(refusal([&] { s->set({{"web.transmit", "home"}}, false); }), no);
    CHECK_EQ(refusal([&] { s->set({{"transmit.rx_only", true}}, false); }), "");
    CHECK_EQ(refusal([&] { s->set({{"radio.volume", 9}, {"transmit.rx_only", false}}, false); }), no);
    CHECK_EQ(s->settings().at("transmit.rx_only"), json(true));
    s->set({{"transmit.allowed", "anywhere"}}, true);
    CHECK_EQ(refusal([&] { s->reset("transmit.", false); }), no);
    CHECK_EQ(s->settings().at("transmit.allowed"), json("anywhere"));
    CHECK_EQ(s->settings().at("radio.volume"), json(30));
    CHECK_EQ(refusal([&] { s->set({{"transmit.rx_only", false}, {"web.transmit", "home"}}, true); }), "");
}

// It's on in a new radio, and a backup from when it was off doesn't turn it off.
void test_rx_only_stays_on() {
    const std::string folder = test_folder("rx-only"), off = folder + "off.db", on = folder + "on.db";
    const auto rx_only = [](Opened& s) { return s->settings().at("transmit.rx_only"); };
    {
        Opened old(folder + "old.db");
        CHECK_EQ(rx_only(old), json(true));
        old->export_to(on, true, true);
        old->set({{"transmit.rx_only", false}, {"radio.volume", 61}}, true);
        old->export_to(off, true, true);
    }
    const std::string path = folder + "settings.db";
    {
        Opened s(path);
        s->import_from(off, true);
        CHECK_EQ(s->settings().at("radio.volume"), json(61));
        CHECK_EQ(rx_only(s), json(true));
        s->save();
    }
    Opened s(path);
    CHECK_EQ(rx_only(s), json(true));
    s->set({{"transmit.rx_only", false}}, true);
    s->import_from(off, true);
    CHECK_EQ(rx_only(s), json(false));
    s->import_from(on, true);
    CHECK_EQ(rx_only(s), json(true));
    s->set({{"transmit.rx_only", false}}, true);
    s->reset("", true);
    CHECK_EQ(rx_only(s), json(true));
}

// Going back a version must not lose what the newer one had.
void test_what_a_newer_version_wrote() {
    const std::string path = test_folder("newer") + "settings.db";
    { Opened s(path); }
    sql(path,
        "INSERT INTO settings VALUES('radio.from_the_future','\"yes\"'),('radio.agc','\"warp\"'),"
        "('radio.volume','not json'),(x'ff00','1'); ALTER TABLE memories ADD COLUMN colour TEXT;"
        "CREATE TABLE more(x); PRAGMA user_version=9");
    {
        Opened s(path);
        CHECK_EQ(s.trouble, "");
        CHECK(!s->settings().contains("radio.from_the_future"));
        CHECK_EQ(s->settings().at("radio.agc"), list().at("radio.agc")["start"]);
        s->set({{"radio.squelch", 3}}, true);
        s->memory_add({{"hz", 14285000}, {"mode", "usb"}});
        s->reset("display.", true);
        s->save();
    }
    Db db(path, settings_layout);
    CHECK_EQ(db.row("SELECT value FROM settings WHERE name='radio.from_the_future'")["value"],
             json("\"yes\""));
    CHECK_EQ(db.row("SELECT value FROM settings WHERE name='radio.agc'")["value"], json("\"warp\""));
    CHECK_EQ(db.row("PRAGMA user_version")["user_version"], json(9));
}

void test_secrets() {
    const std::string folder = test_folder("secrets"), path = folder + "settings.db", word = "correct horse";
    {
        Opened s(path);
        CHECK_EQ(s->secrets_set().at("hotspot.password"), json(false));
        s->set_secret("hotspot.password", word);
        CHECK(!refusal([&] { s->set_secret("hotspot.password", "short"); }).empty());
        CHECK(!refusal([&] { s->set_secret("radio.volume", "5"); }).empty());
        CHECK(!refusal([&] { s->secret("radio.volume"); }).empty());
        CHECK(!refusal([&] { s->set({{"hotspot.password", "another one"}}, true); }).empty());
        s->save();
        CHECK(s->settings().dump().find(word) == std::string::npos);
        CHECK(!s->settings().contains("hotspot.password"));
        CHECK_EQ(s->secrets_set().at("hotspot.password"), json(true));

        // Not even a trace of it in a copy that's made without the passwords.
        s->export_to(folder + "without.db", true, false);
        CHECK(contents(folder + "without.db").find("correct") == std::string::npos);
        s->export_to(folder + "with.db", true, true);
        CHECK(contents(folder + "with.db").find(word) != std::string::npos);
    }
    {
        Opened s(path);
        CHECK_EQ(s->secret("hotspot.password"), json(word));
        s->set_secret("hotspot.password", "");
        s->save();
        CHECK_EQ(s->secret("hotspot.password"), json());
    }
    Opened s(path);
    CHECK_EQ(s->secret("hotspot.password"), json());
    s->set_secret("tunnel.key", "abc");
    s->reset("", true);
    CHECK_EQ(s->secret("tunnel.key"), json());

    // What was taken out isn't left in any of the files, while they are still in use.
    s->set_secret("hotspot.password", word);
    s->save();
    CHECK((contents(path) + contents(path + "-wal")).find(word) != std::string::npos);
    s->set_secret("hotspot.password", "");
    s->save();
    CHECK(contents(path).find(word) == std::string::npos);
    CHECK(contents(path + "-wal").find(word) == std::string::npos);
    s->set_secret("hotspot.password", word);
    s->save();
    s->set_secret("hotspot.password", "another one");
    s->save();
    CHECK((contents(path) + contents(path + "-wal")).find(word) == std::string::npos);

    // Nor in what was put aside: a copy that was cut off by a power cut, or a damaged file.
    const char* aside[] = {".yesterday", ".yesterday.new", ".broken", ".broken-wal"};
    for (const char* end : aside) std::ofstream(path + end) << word;
    forget_copies(path);
    for (const char* end : aside) check_that(!fs::exists(path + end), end, __FILE__, __LINE__);
    CHECK(fs::exists(path));
}

void test_kept() {
    const std::string path = test_folder("kept") + "settings.db";
    const json place = {{"vfo", "A"}, {"vfos", {{"A", {{"hz", 14285000}, {"mode", "usb"}}}}}};
    {
        Opened s(path);
        CHECK_EQ(s->kept("place"), json());
        s->keep("place", {{"old", 1}});
        s->keep("place", place);
        CHECK(!refusal([&] { s->keep("place", std::string(300'000, 'x')); }).empty());
        CHECK(!refusal([&] { s->keep("", 1); }).empty());
        s->save();
    }
    CHECK_EQ(Opened(path)->kept("place"), place);
}

void test_memories() {
    const std::string path = test_folder("memories") + "settings.db";
    const auto order = [](Store& s) {
        std::string all;
        for (const auto& m : s.memories()) all += m["name"].get<std::string>() + ",";
        return all;
    };
    {
        Opened s(path);
        CHECK_EQ(s->memory_add({{"hz", 14285000}, {"mode", "usb"}})["name"], json("14.285 USB"));
        CHECK_EQ(s->memory_add({{"hz", 3760500}, {"mode", "lsb"}, {"name", " "}})["name"],
                 json("3.7605 LSB"));
        s->memory_add({{"hz", 8957000}, {"mode", "usb"}, {"name", "Shannon Volmet"}});
        CHECK_EQ(refusal([&] { s->memory_add({{"hz", 8957000}, {"mode", "usb"}}); }),
                 "Already in Memories, as Shannon Volmet.");
        CHECK_EQ(refusal([&] { s->memory_add({{"hz", 8957000}, {"mode", "am"}, {"name", "Same in AM"}}); }),
                 "");
        for (const json& bad : {json{{"hz", 0}, {"mode", "usb"}}, json{{"hz", -5}, {"mode", "usb"}},
                                json{{"hz", 1e18}, {"mode", "usb"}}, json{{"hz", "1"}, {"mode", "usb"}},
                                json{{"hz", 7000000}, {"mode", "ssb"}}, json{{"hz", 7000000}, {"mode", 1}},
                                json{{"hz", 7000000}, {"mode", "usb"}, {"name", "a\nb"}},
                                json{{"hz", 7000000}, {"mode", "usb"}, {"name", std::string(32, 'a')}}})
            check_that(!refusal([&] { s->memory_add(bad); }).empty(), bad.dump().c_str(), __FILE__, __LINE__);

        const int64_t shannon = s->memories()[2]["id"];
        s->memory_move(shannon, 1);
        CHECK_EQ(order(*s.store), "Shannon Volmet,14.285 USB,3.7605 LSB,Same in AM,");
        s->memory_move(shannon, 99);
        CHECK_EQ(order(*s.store), "14.285 USB,3.7605 LSB,Same in AM,Shannon Volmet,");
        s->memory_move(shannon, 3);
        CHECK_EQ(order(*s.store), "14.285 USB,3.7605 LSB,Shannon Volmet,Same in AM,");
        s->memory_change({{"id", shannon}, {"name", "Volmet"}});
        CHECK_EQ(refusal([&] { s->memory_change({{"id", shannon}, {"mode", "am"}}); }),
                 "Already in Memories, as Same in AM.");
        s->memory_remove(s->memories()[0]["id"]);
        CHECK(!refusal([&] { s->memory_remove(4711); }).empty());
        CHECK(!refusal([&] { s->memory_move(4711, 1); }).empty());
        CHECK(!refusal([&] { s->memory_change({{"id", 4711}, {"name", "x"}}); }).empty());
        s->memory_move(shannon, std::numeric_limits<int64_t>::max());
        CHECK_EQ(order(*s.store), "3.7605 LSB,Same in AM,Volmet,");
        s->memory_move(shannon, std::numeric_limits<int64_t>::min());
        CHECK_EQ(order(*s.store), "Volmet,3.7605 LSB,Same in AM,");
        s->memory_move(shannon, 2);
    }
    Opened s(path);
    CHECK_EQ(order(*s.store), "3.7605 LSB,Volmet,Same in AM,");
    for (int64_t hz = 7000000; s->memories().size() < 100; hz += 1000)
        s->memory_add({{"hz", hz}, {"mode", "lsb"}});
    CHECK_EQ(refusal([&] { s->memory_add({{"hz", 1}, {"mode", "lsb"}}); }),
             "Memories is full. Delete one first.");
}

void test_damage() {
    const std::string path = test_folder("damage") + "settings.db";
    const auto ruin = [&](std::streamoff at) {
        std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
        file.seekp(at);
        file << std::string(3000, '\x5a');
    };
    {
        Opened s(path);
        s->set({{"radio.volume", 77}}, true);
        s->save();
    }
    copy_for_tomorrow(path);
    {
        Opened s(path);
        s->set({{"radio.volume", 78}}, true);
        s->save();
    }
    ruin(0);
    {
        Opened s(path);
        CHECK_EQ(s.trouble, "Your settings were damaged. Yesterday's copy is back.");
        CHECK_EQ(s->settings().at("radio.volume"), json(77));
        CHECK(fs::exists(path + ".broken"));
    }
    { CHECK_EQ(Opened(path).trouble, ""); }
    // The middle of the file, which only a proper check finds.
    ruin(4096);
    CHECK_EQ(Opened(path)->settings().at("radio.volume"), json(77));
    // The copy as well.
    ruin(0);
    std::ofstream(path + ".yesterday") << "nothing useful";
    {
        Opened s(path);
        CHECK_EQ(s.trouble, "Your settings were damaged, and there was no copy. It starts empty.");
        CHECK_EQ(s->settings().at("radio.volume"), json(30));
        s->set({{"radio.volume", 79}}, true);
        s->save();
    }
    CHECK_EQ(Opened(path)->settings().at("radio.volume"), json(79));
    // Cut to nothing, as a card does that lies about having written.
    copy_for_tomorrow(path);
    fs::resize_file(path, 0);
    CHECK_EQ(Opened(path)->settings().at("radio.volume"), json(79));
}

// Nothing is wrong with a file that another program has for a moment. It isn't put aside for that.
void test_a_file_thats_busy() {
    const std::string path = test_folder("busy") + "settings.db";
    for (int volume : {51, 52}) {
        Opened s(path);
        s->set({{"radio.volume", volume}}, true);
        s->save();
        if (volume == 51) copy_for_tomorrow(path);
    }
    sqlite3* other = nullptr;
    sqlite3_open(path.c_str(), &other);
    CHECK_EQ(sqlite3_exec(other, "PRAGMA locking_mode=EXCLUSIVE; BEGIN EXCLUSIVE", nullptr, nullptr, nullptr),
             SQLITE_OK);
    try {
        Opened s(path);
        CHECK(!"it can't have opened");
    } catch (const std::exception&) {
        // The service ends, and systemd starts it again.
    }
    sqlite3_close(other);
    CHECK(!fs::exists(path + ".broken"));
    Opened s(path);
    CHECK_EQ(s.trouble, "");
    CHECK_EQ(s->settings().at("radio.volume"), json(52));
}

// Damage that's only met later ends the program, and the next start repairs it.
void test_damage_while_in_use() {
    const std::string path = test_folder("later") + "settings.db";
    {
        Opened s(path);
        s->set({{"radio.volume", 66}}, true);
        for (int i = 0; i < 40; ++i) s->keep("app" + std::to_string(i), std::string(4000, 'x'));
        s->save();
    }
    copy_for_tomorrow(path);
    const pid_t child = fork();
    if (!child) {
        std::string trouble;
        const auto db = open_or_repair(path, settings_layout, "", trouble);
        db->script("PRAGMA cache_size=1; PRAGMA shrink_memory");
        std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
        file.seekp(4096);
        file << std::string(100'000, '\x5a') << std::flush;
        try {
            db->rows("SELECT * FROM kept");
        } catch (const std::exception&) {
        }
        _exit(77);
    }
    int status = 0;
    waitpid(child, &status, 0);
    CHECK_EQ(WEXITSTATUS(status), 1);
    Opened s(path);
    CHECK_EQ(s.trouble, "Your settings were damaged. Yesterday's copy is back.");
    CHECK_EQ(s->settings().at("radio.volume"), json(66));
    CHECK(!fs::exists(path + ".damaged"));

    // A database, but somebody else's.
    fs::remove_all(fs::path(path).parent_path());
    fs::create_directories(fs::path(path).parent_path());
    sql(path, "CREATE TABLE settings(something)");
    CHECK_EQ(Opened(path).trouble, "Your settings were damaged, and there was no copy. It starts empty.");
}

void test_a_card_that_cant_be_written() {
    // A folder that can't be made, because there's a file in its place.
    const std::string folder = test_folder("readonly");
    std::ofstream(folder + "file") << "x";
    fs::create_directories(std::string(std::getenv("OX62_ROOT")) + "/run/ox62");
    Opened s(folder + "file/settings.db");
    CHECK_EQ(s.trouble, "The card can't be written to. What you change is lost when you switch off.");
    s->set({{"radio.volume", 12}}, true);
    s->save();
    CHECK_EQ(s->settings().at("radio.volume"), json(12));
}

// No file can grow while this is there, as on a full card.
struct FullCard {
    rlimit before{};
    explicit FullCard(rlim_t bytes) {
        signal(SIGXFSZ, SIG_IGN);
        getrlimit(RLIMIT_FSIZE, &before);
        const rlimit now{bytes, before.rlim_max};
        setrlimit(RLIMIT_FSIZE, &now);
    }
    ~FullCard() { setrlimit(RLIMIT_FSIZE, &before); }
};

void test_a_full_card() {
    const std::string folder = test_folder("full"), path = folder + "settings.db", file = folder + "b.db";
    size_t saved = 0;
    {
        Opened old(folder + "old.db");
        old->set({{"radio.volume", 61}}, true);
        old->export_to(file, true, true);
    }
    {
        Opened s(path);
        // The backup needs 32 KB beside it to be opened, and this file's changes have more already.
        for (int64_t hz = 7100000; fs::file_size(path + "-wal") < 40'000; hz += 1000)
            s->memory_add({{"hz", hz}, {"mode", "lsb"}});
        saved = s->memories().size();
        const FullCard full(40'000);
        CHECK(!refusal([&] { s->memory_add({{"hz", 7200000}, {"mode", "lsb"}}); }).empty());
        CHECK_EQ(s->memories().size(), saved);
        // A backup without Memories in it only waits to be saved, and what changed is told.
        CHECK_EQ(s->import_from(file, true), json({{"radio.volume", 61}}));
        CHECK(!refusal([&] { s->save(); }).empty());
        CHECK(s->unsaved());
    }
    {
        Opened s(path);
        s->set({{"radio.volume", 62}}, true);
        {
            const FullCard full(4096);
            CHECK(!refusal([&] { s->save(); }).empty());
        }
        s->save();  // there's room again
        CHECK(!s->unsaved());
    }
    Opened s(path);
    CHECK_EQ(s->settings().at("radio.volume"), json(62));
    CHECK_EQ(s->memories().size(), saved);
}

// Nor even read: here it's a folder that is in the file's place.
void test_a_card_that_cant_be_read() {
    const std::string path = test_folder("unreadable") + "settings.db";
    fs::create_directories(path + "/something");
    Opened s(path);
    CHECK_EQ(s.trouble, "The card can't be written to. What you change is lost when you switch off.");
    s->set({{"radio.volume", 13}}, true);
    s->save();
    CHECK_EQ(s->settings().at("radio.volume"), json(13));
    CHECK(fs::is_directory(path + "/something"));
}

void test_backup() {
    const std::string folder = test_folder("backup"), file = folder + "b.db";
    {
        Opened old(folder + "old.db");
        old->set(
            {{"radio.volume", 11}, {"web.transmit", "home"}, {"transmit.split", true}, {"transmit.watts", 3}},
            true);
        old->memory_add({{"hz", 14285000}, {"mode", "usb"}, {"name", "Old"}});
        old->set_secret("hotspot.password", "from before");
        old->keep("scanner", {{"list", "memories"}});
        old->export_to(file, true, true);
        old->export_to(folder + "bare.db", false, false);
    }
    Opened s(folder + "new.db");
    s->memory_add({{"hz", 7100000}, {"mode", "lsb"}, {"name", "New"}});
    s->set({{"radio.volume", 22}, {"display.brightness", 35}}, true);
    s->set_secret("tunnel.key", "mine");

    // Without Memories and passwords, the ones that are here stay.
    s->import_from(folder + "bare.db", false);
    CHECK_EQ(s->settings().at("radio.volume"), json(11));
    CHECK_EQ(s->settings().at("display.brightness"), list().at("display.brightness")["start"]);
    CHECK_EQ(s->memories()[0]["name"], json("New"));
    CHECK_EQ(s->secret("tunnel.key"), json("mine"));
    // From the web page it can't be a way round "Change this at the radio."
    CHECK_EQ(s->settings().at("web.transmit"), json("off"));
    // `at_radio` false only says that somebody has thought about it.
    CHECK_EQ(list().at("transmit.watts").at("at_radio"), json(false));
    CHECK_EQ(s->settings().at("transmit.watts"), json(3));

    const json changed = s->import_from(file, true);
    CHECK_EQ(changed, json({{"web.transmit", "home"}}));
    CHECK_EQ(s->settings().at("transmit.split"), json(false));
    CHECK_EQ(s->memories().size(), size_t{1});
    CHECK_EQ(s->memories()[0]["name"], json("Old"));
    CHECK_EQ(s->secret("hotspot.password"), json("from before"));
    CHECK_EQ(s->kept("scanner"), json({{"list", "memories"}}));

    // A radio that was made safe stays that way, also when the backup is from when it wasn't.
    {
        Opened before(folder + "sends.db");
        before->set({{"transmit.rx_only", false}, {"radio.volume", 12}}, true);
        before->export_to(file, false, false);
    }
    for (const bool shut : {true, false}) {
        s->set({{"transmit.rx_only", shut}}, true);
        s->set({{"radio.volume", 22}}, true);
        s->import_from(file, true);
        CHECK_EQ(s->settings().at("transmit.rx_only"), json(shut));
        CHECK_EQ(s->settings().at("radio.volume"), json(12));
    }
}

void test_hostile_backups() {
    const std::string folder = test_folder("hostile"), file = folder + "b.db";
    Opened s(folder + "settings.db");
    s->set({{"radio.volume", 33}}, true);
    s->memory_add({{"hz", 7100000}, {"mode", "lsb"}, {"name", "Mine"}});
    const auto refused = [&](const std::string& change) {
        fs::remove(file);
        s->export_to(file, true, true);
        if (!change.empty()) sql(file, change);
        const std::string why = refusal([&] { s->import_from(file, false); });
        CHECK_EQ(s->settings().at("radio.volume"), json(33));
        CHECK_EQ(s->memories().size(), size_t{1});
        CHECK_EQ(s->memories()[0]["name"], json("Mine"));
        return why;
    };
    CHECK_EQ(refused("PRAGMA user_version=99"), "This backup is from a newer OX62. Update first.");
    CHECK_EQ(refused("DROP TABLE memories"), "This file is damaged.");
    CHECK_EQ(refused("PRAGMA user_version=0"), "This file is damaged.");
    CHECK_EQ(
        refused(
            "DELETE FROM memories; INSERT INTO memories VALUES(1,1,7000000,'usb','Fine'),(2,2,-1,'usb','')"),
        "That isn't a frequency.");
    // Values that aren't allowed are as if they weren't there.
    CHECK_EQ(refused("INSERT INTO settings VALUES('radio.squelch','1e999'),('radio.agc','[[[['),('x','')"),
             "");
    // Refused as a whole, also when what's wrong comes last. Afterwards nothing is waiting to be saved
    // either.
    const std::string others =
        "UPDATE settings SET value='34' WHERE name='radio.volume'; UPDATE memories SET "
        "name='Theirs'; INSERT INTO kept VALUES('";
    CHECK(!refused(others + std::string(61, 'x') + "','1')").empty());
    CHECK(!refused(others + "','1')").empty());
    CHECK(!refused(others + "big',json_quote(printf('%.300000c','x')))").empty());
    CHECK(!s->unsaved());
    // Only our own tables. Anything else could do whatever it likes when it's read, or never come to an end.
    CHECK_EQ(refused("DROP TABLE kept; CREATE VIEW kept AS WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT "
                     "i+1 FROM n LIMIT 9) SELECT 'n'||i AS name, i AS value FROM n"),
             "This file is damaged.");
    CHECK_EQ(refused("CREATE TRIGGER t AFTER INSERT ON settings BEGIN DELETE FROM settings; END"),
             "This file is damaged.");
    CHECK_EQ(refused("DROP TABLE kept; CREATE TABLE kept(name TEXT, value TEXT AS (hex(zeroblob(9))))"),
             "This file is damaged.");
    std::ofstream(file, std::ios::trunc) << "Not a database at all, but long enough to be looked at.";
    CHECK_EQ(refusal([&] { s->import_from(file, false); }), "This file is damaged.");
    CHECK_EQ(refusal([&] { s->import_from(folder + "none.db", false); }), "There's no backup there.");
    CHECK_EQ(refusal([&] { s->import_from("/dev/zero", false); }), "There's no backup there.");
}

// A power cut can lose the end of what Linux hadn't written yet. Whatever is left has to open, with all that
// was there before.
void test_a_torn_end() {
    const std::string folder = test_folder("torn"), path = folder + "settings.db", copy = folder + "after.db";
    Opened s(path);
    std::vector<std::uintmax_t> sizes;
    for (int volume = 0; volume <= 40; ++volume) {
        s->set({{"radio.volume", volume}}, true);
        s->save();
        sizes.push_back(fs::file_size(path + "-wal"));
    }
    for (std::uintmax_t cut = 0; cut <= sizes.back(); cut += 997) {
        for (const char* end : {".yesterday", ".broken", ".broken-wal", "-shm"}) fs::remove(copy + end);
        fs::copy_file(path, copy, fs::copy_options::overwrite_existing);
        fs::copy_file(path + "-wal", copy + "-wal", fs::copy_options::overwrite_existing);
        fs::resize_file(copy + "-wal", cut);
        const auto whole = std::upper_bound(sizes.begin(), sizes.end(), cut) - sizes.begin();
        Opened after(copy);
        CHECK_EQ(after.trouble, "");
        // Everything whose writing had finished is there.
        CHECK_EQ(after->settings().at("radio.volume"), json(whole ? whole - 1 : 30));
    }
}
}  // namespace

int main() {
    test_set_and_reset();
    test_only_at_the_radio();
    test_rx_only_stays_on();
    test_what_a_newer_version_wrote();
    test_secrets();
    test_kept();
    test_memories();
    test_damage();
    test_a_file_thats_busy();
    test_damage_while_in_use();
    test_a_card_that_cant_be_written();
    test_a_full_card();
    test_a_card_that_cant_be_read();
    test_backup();
    test_hostile_backups();
    test_a_torn_end();
    return checks_failed();
}
