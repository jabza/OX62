// Which list is used, and what a download has to be before it takes the place of the old one.
#include <sqlite3.h>

#include <filesystem>
#include <fstream>
#include <iterator>

#include "check.hpp"
#include "common/loop.hpp"
#include "common/paths.hpp"
#include "common/releases.hpp"
#include "lists.hpp"
#include "stations.hpp"
#include "update.hpp"

using namespace ox::stations;
namespace fs = std::filesystem;

static const std::string good = TEST_LISTS "/stations.db";
static fs::path folder;

// In place of the one in common, so that nothing here goes to the internet.
std::string ox::release_file(const std::string& release, const std::string& file) {
    CHECK_EQ(release + "/" + file, "stations/stations.db");
    return "file://" + (folder / "there.db").string();
}

static void run(const std::string& command) {
    if (std::system(command.c_str()) != 0) CHECK_EQ(command, "a command that works");
}
static void sql(const fs::path& file, const std::string& text) {
    sqlite3* db = nullptr;
    sqlite3_open(file.c_str(), &db);
    CHECK_EQ(sqlite3_exec(db, text.c_str(), nullptr, nullptr, nullptr), SQLITE_OK);
    sqlite3_close(db);
}
static fs::path copy(const std::string& name) {
    fs::copy_file(good, folder / name, fs::copy_options::overwrite_existing);
    return folder / name;
}
// A copy whose bytes from one place on are lost.
static fs::path cut_off(const std::string& name, uintmax_t at) {
    const fs::path p = copy(name);
    fs::resize_file(p, at);
    return p;
}
static void sign(const fs::path& file, const std::string& key) {
    run(TOOLS "/sign.sh " + file.string() + " " + (folder / (key + ".key")).string() + " " +
        (folder / (key + ".crt")).string());
}

static void which_list() {
    CHECK_EQ(open_newest(good, folder / "none").made, "2026-12-31");
    CHECK(!open_newest(folder / "none", folder / "none").db);
    const fs::path other = copy("other.db");
    // The same age: the system's own.
    CHECK(!open_newest(good, other).downloaded);
    sql(other, "UPDATE info SET value = '2027-01-15' WHERE key = 'made'");
    CHECK(open_newest(good, other).downloaded);
    CHECK_EQ(open_newest(good, other).made, "2027-01-15");
    CHECK(open_newest(folder / "none", other).downloaded);
    // A system update brought a newer one than the one downloaded before.
    CHECK(!open_newest(other, good).downloaded);
    // Newer, but it can't be used.
    for (const char* change : {"PRAGMA user_version = 2", "PRAGMA application_id = 5",
                               "DELETE FROM schedule WHERE hz > 5000000", "DROP TABLE schedule"}) {
        const fs::path bad = folder / "bad.db";
        fs::copy_file(other, bad, fs::copy_options::overwrite_existing);
        sql(bad, change);
        CHECK(!open_newest(good, bad).downloaded);
    }
    for (uintmax_t size :
         {uintmax_t{0}, uintmax_t{50}, uintmax_t{5000}, fs::file_size(good) / 2, fs::file_size(good) - 4096})
        CHECK(!open_newest(good, cut_off("short.db", size)).downloaded);
    std::ofstream(folder / "text.db") << std::string(5000, 'x');
    CHECK(!open_newest(good, folder / "text.db").downloaded);
    CHECK(!open_towns(folder / "text.db"));
}

static void signatures() {
    const fs::path file = copy("signed.db");
    sign(file, "ours");
    const std::string sig = file.string() + ".sig", keyring = folder / "ours.crt";
    CHECK(is_signed(file, sig, keyring));
    CHECK(!is_signed(file, sig, folder / "theirs.crt"));
    CHECK(!is_signed(file, folder / "none", keyring));
    CHECK(!is_signed(file, sig, folder / "none"));
    CHECK(!is_signed(file, file, keyring));  // not a signature at all
    sign(file, "theirs");
    CHECK(!is_signed(file, sig, keyring));
    sign(file, "ours");
    // One other byte.
    std::fstream f(file, std::ios::in | std::ios::out | std::ios::binary);
    f.seekp(100'000);
    f.put('\x55');
    f.close();
    CHECK(!is_signed(file, sig, keyring));
    // A signature that brings its own text along says nothing about the file.
    run("openssl cms -sign -binary -nodetach -in " + good + " -inkey " + (folder / "ours.key").string() +
        " -signer " + keyring + " -outform DER -out " + sig);
    CHECK(!is_signed(file, sig, keyring));
}

struct Result {
    bool newer = false;
    std::string error;
};
static Result update(const std::string& address, const std::string& have = "2026-01-01") {
    const Download what{address, folder / "ours.crt", folder / "data" / "stations.db", have};
    try {
        return {update_list(what, [](int) { return true; }), ""};
    } catch (const UpdateFailed& e) {
        return {false, e.what()};
    }
}
static std::string bytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

static void updates() {
    const fs::path there = copy("there.db"), mine = folder / "data" / "stations.db";
    const std::string address = "file://" + there.string();
    sign(there, "ours");
    CHECK(update(address).newer);
    CHECK_EQ(bytes(mine) == bytes(there), true);
    const Result same = update(address, "2026-12-31");
    CHECK(!same.newer && same.error.empty());
    CHECK(!update(address, "2027-01-01").newer);

    // Whatever goes wrong, the list in use stays, and nothing else is left behind.
    const std::string before = bytes(mine);
    const auto refuses = [&](const std::string& from, const std::string& word) {
        const Result r = update(from);
        CHECK(!r.newer);
        if (!CHECK(r.error.find(word) != std::string::npos)) std::fprintf(stderr, "%s\n", r.error.c_str());
        CHECK_EQ(bytes(mine) == before, true);
        CHECK_EQ(std::distance(fs::directory_iterator(folder / "data"), {}), 1);
    };
    refuses("file://" + (folder / "nothing.db").string(), "no new station lists");
    refuses("http://127.0.0.1:9/stations.db", "no internet");
    sign(there, "theirs");
    refuses(address, "isn't from OX62");
    sql(there, "PRAGMA user_version = 2");
    sign(there, "ours");
    refuses(address, "newer OX62");
    fs::copy_file(good, there, fs::copy_options::overwrite_existing);
    fs::resize_file(there, 90'000);
    sign(there, "ours");
    refuses(address, "damaged");
    fs::resize_file(there, 30'000'000);
    refuses(address, "stopped");
}

static void on_a_thread() {
    const fs::path there = copy("there.db");
    sign(there, "ours");
    const Download what{"file://" + there.string(), folder / "ours.crt", folder / "threaded" / "stations.db",
                        ""};
    int done = 0, last = -1;
    ox::Loop loop;
    Updater updater(loop);
    const auto on_progress = [&](int percent) {
        CHECK(percent >= last && percent <= 100);
        last = percent;
    };
    const auto on_done = [&](bool newer, const std::string& error) {
        CHECK(newer && error.empty() && !updater.running());
        loop.after(ox::Millis(20), [&] { loop.stop(); });
        ++done;
    };
    updater.start(what, on_progress, on_done);
    updater.start(what, on_progress, on_done);  // one at a time
    CHECK(updater.running());
    loop.run();
    CHECK_EQ(done, 1);
    CHECK_EQ(last, 100);
}

static void switched_off_halfway() {
    const Download what{"file://" + (folder / "there.db").string(), folder / "ours.crt",
                        folder / "halfway" / "stations.db", ""};
    ox::Loop loop;
    int calls = 0;
    {
        Updater(loop).start(what, [&](int) { ++calls; }, [&](bool, const std::string&) { ++calls; });
    }
    loop.after(ox::Millis(20), [&] { loop.stop(); });
    loop.run();
    CHECK_EQ(calls, 0);
}

// The button in Settings, from the start to the new names.
static void over_the_bus() {
    const fs::path there = copy("there.db");
    sql(there,
        "UPDATE info SET value = '2027-01-15' WHERE key = 'made'; UPDATE schedule SET name = 'The New One' "
        "WHERE name = 'The Buzzer'");
    sql(there, "UPDATE special SET name = 'The New One' WHERE name = 'The Buzzer'");
    sign(there, "ours");
    fs::create_directories(fs::path(ox::paths::keyring()).parent_path());
    fs::copy_file(folder / "ours.crt", ox::paths::keyring());
    fs::create_directories(ox::paths::share(""));
    fs::copy_file(good, ox::paths::share("stations.db"));

    ox::Loop loop;
    ox::Bus bus(loop), theirs(loop);
    Stations stations(bus);
    ox::Client client(theirs, "Stations");
    std::vector<ox::json> states;
    std::vector<std::string> names;
    const auto name = [&](auto then) {
        client.look("name", {{"hz", 4'625'000}}, [&, then](const ox::Answer& a) {
            names.push_back(a.value["name"]);
            then();
        });
    };
    // Each step begins when the one before has ended.
    int ended = 0;
    client.follow("lists", [&](const ox::json& v) {
        states.push_back(v);
        if (v["message"] == "" || v["updating"] == true) return;
        if (++ended == 1) name([&] { client.change("update_lists"); });
        if (ended == 2) {
            sign(there, "theirs");
            client.change("update_lists");
        }
        if (ended == 3) name([&] { loop.stop(); });
    });
    name([&] { client.change("update_lists"); });
    loop.after(ox::Millis(20'000), [&] { loop.stop(); });
    loop.run();

    CHECK_EQ(ended, 3);
    CHECK_EQ(names.size(), 3u);
    if (check_failures) return;
    CHECK(names[0] == "The Buzzer" && names[1] == "The New One" && names[2] == "The New One");
    CHECK_EQ(states.front()["from"], "system");
    std::vector<ox::json> after;
    for (const auto& s : states)
        if (s["message"] != "" && s["updating"] == false) after.push_back(s);
    CHECK_EQ(after[0]["message"], "The station lists are up to date now.");
    CHECK_EQ(after[0]["from"], "download");
    CHECK_EQ(after[0]["made_time"], 1799971200);
    CHECK_EQ(after[0]["failed"], false);
    CHECK_EQ(after[1]["message"], "You already have the newest station lists.");
    CHECK_EQ(after[2]["failed"], true);
    CHECK(after[2]["message"].get<std::string>().find("isn't from OX62") != std::string::npos);
    CHECK_EQ(after[2]["from"], "download");
}

int main() {
    folder = fs::path(std::getenv("OX62_ROOT")) / "update";
    fs::create_directories(folder);
    for (const char* key : {"ours", "theirs"})
        run(MAKE_KEY + (" " + (folder / key).string()) + ".key " + (folder / key).string() +
            ".crt 2>/dev/null");
    which_list();
    signatures();
    updates();
    on_a_thread();
    switched_off_halfway();
    over_the_bus();
    return checks_failed();
}
