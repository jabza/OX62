// Backups, with a Settings and a Logbook of our own, and files that somebody has been at.
#include "../backup.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "../files.hpp"
#include "../xgf.hpp"
#include "check.hpp"
#include "common/paths.hpp"
#include "radio.hpp"

using namespace ox;
using namespace ox::system;
namespace fs = std::filesystem;

namespace {
void put(const std::string& path, const std::string& text) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path) << text;
}
const std::string wifi = "[connection]\nid=Home\ntype=wifi\n\n[wifi-security]\npsk=correct horse\n";
std::string networks() {
    return place("/var/lib/NetworkManager/system-connections/");
}

struct World {
    Loop loop;
    Bus theirs{loop}, ours{loop};
    FakeRadio radio;
    Settings settings{ours};
    Kept kept;
    Screen screen{ours};
    int restarts = 0;
    bool may_restart = true;
    std::vector<json> asked;
    std::map<std::string, std::string> taken_in;  // what Settings and the Logbook got back
    std::string refuse;
    Backup backup;

    explicit World(const json& start = json::object(), const std::string& version = "1.0.0")
        : radio(theirs, start),
          backup(
              ours, settings, kept, screen, version, [] {},
              [this] {
                  if (!may_restart) throw Refused("The radio firmware is being written.");
                  ++restarts;
              }) {
        const auto leaves = [this](const std::string& name) {
            return [this, name](const json& a, const Caller&) -> json {
                asked.push_back(a);
                put(paths::data("backup/" + name), "what is in " + name);
                return {{"file", name}};
            };
        };
        const auto takes = [this](const std::string& name) {
            return [this, name](const json& a, const Caller&) -> json {
                if (!refuse.empty()) throw Refused(refuse);
                asked.push_back(a);
                taken_in[name] = read_file(paths::data("backup/" + name));
                fs::remove(paths::data("backup/" + name));
                return nullptr;
            };
        };
        radio.settings_service.change("export", leaves("settings.db"));
        radio.settings_service.change("import", takes("settings.db"));
        radio.logbook.change("export", leaves("logbook.db"));
        radio.logbook.change("import", takes("logbook.db"));
        radio.logbook.start();
        bool ready = false;
        settings.when_ready([&] { ready = true; });
        CHECK(until(loop, [&] { return ready; }));
    }
    json files() { return backup.list()["files"]; }
    std::string finished() {
        CHECK(until(loop, [&] { return !backup.list()["result"].is_null() || restarts; }));
        wait(loop, Millis(50));
        return restarts ? "restarts" : backup.list()["result"]["words"].get<std::string>();
    }
    std::string save() {
        backup.save();
        return finished();
    }
    std::string bring_back(const std::string& id, bool at_radio = true) {
        CHECK(until(loop, [&] { return !files().empty(); }));
        try {
            backup.bring_back(id, at_radio);
        } catch (const Refused& e) {
            return e.what();
        }
        return finished();
    }
};

std::string card(const std::string& name = "") {
    return paths::data("backups/" + name);
}

void tars() {
    const std::vector<TarFile> files = {{"about.json", "{}"},
                                        {"empty", ""},
                                        {"exactly", std::string(512, 'x')},
                                        {"settings.db", std::string("a\0b", 3)}};
    const std::string tar = make_tar(files);
    CHECK(read_tar(tar) == files);
    CHECK_EQ(read_tar(tar, true).size(), 1u);
    // Every computer can open it.
    put(place("/t.tar"), tar);
    CHECK(std::system(
              ("tar -xOf " + place("/t.tar") + " settings.db | cmp -s - '" + place("/s") + "' || test $? = 2")
                  .c_str()) == 0);
    // Cut off anywhere, or with a byte changed in a header: nothing.
    for (size_t size = 0; size + 512 < tar.size(); size += 100) CHECK(read_tar(tar.substr(0, size)).empty());
    for (const size_t at : {0, 101, 124, 130, 150, 156, 257, 400}) {
        std::string bad = tar;
        bad[at] ^= 1;
        CHECK(read_tar(bad).empty());
    }
    CHECK(read_tar("").empty() && read_tar(std::string(5000, 'x')).empty());
    // A size that goes round past the end of the numbers.
    std::string big = tar;
    big.replace(124, 11, "77777777777");
    CHECK(read_tar(big).empty());
}

void saving() {
    put(networks() + "home.nmconnection", wifi);
    put(paths::data("messages/1.wav"), "voice");
    put(paths::data("messages/messages.json"), "[]");
    put(paths::data("messages/1.wav.new"), "half");
    World w;
    CHECK_EQ(w.save(), "Saved on the card. Download it from the web page too.");
    CHECK_EQ(w.files().size(), 1u);
    const json f = w.files()[0];
    CHECK_EQ(f["contents"].dump(), R"(["settings","memories","logbook"])");
    CHECK_EQ(f["version"].get<std::string>(), "1.0.0");
    CHECK_EQ(w.asked[0].dump(), R"({"memories":true,"passwords":false})");
    CHECK(fs::is_empty(paths::data("backup")));  // with no passwords left lying about
    const std::string file = card(f["name"]);
    CHECK(fs::status(file).permissions() == fs::perms::owner_read);
    CHECK_EQ(f["bytes"].get<size_t>(), fs::file_size(file));
    const std::string tar = read_file(file);
    CHECK(tar.find("correct horse") == std::string::npos);  // unless asked for
    CHECK(tar.find("voice") != std::string::npos && tar.find("half") == std::string::npos);

    w.radio.set({{"system.backup_passwords", true},
                 {"system.backup_logbook", false},
                 {"system.backup_memories", false}});
    wait(w.loop, Millis(30));
    CHECK_EQ(w.save(), "Saved on the card. Download it from the web page too.");
    CHECK_EQ(w.asked.back().dump(), R"({"memories":false,"passwords":true})");
    CHECK_EQ(w.files().size(), 2u);  // also when it's the same minute
    CHECK(std::ranges::any_of(
        w.files(), [](const json& x) { return x["contents"] == json({"settings", "passwords"}); }));

    // The newest five stay.
    for (int i = 0; i < 6; ++i) w.save();
    CHECK_EQ(w.files().size(), 5u);
    w.backup.remove(w.files()[0]["id"]);
    CHECK(until(w.loop, [&] { return w.files().size() == 4; }));
}

void to_a_stick() {
    World w({{"system.backup_to", "usb"}});
    CHECK_EQ(w.save(), "Plug in a USB stick first.");
    fs::create_directories(place("/stick"));
    CHECK_EQ(w.save(), "Saved on the USB stick.");
    CHECK(w.files().size() == 1 && w.files()[0]["where"] == "usb");
    // A folder of that name is in the way: the closest to a stick that can't be written.
    fs::remove(place("/stick/" + w.files()[0]["name"].get<std::string>()));
    fs::remove(place("/stick"));
    put(place("/stick"), "not a folder");
    CHECK_EQ(w.save(), "Plug in a USB stick first.");
}

void bringing_back() {
    put(networks() + "home.nmconnection", wifi);
    put(paths::data("messages/2.wav"), "voice");
    std::string id;
    {
        World w({{"system.backup_passwords", true}});
        w.save();
        id = w.files()[0]["id"];
    }
    fs::remove(networks() + "home.nmconnection");
    put(paths::data("messages/2.wav"), "another voice");
    {
        World w;
        CHECK_EQ(w.bring_back(id, false), "restarts");
        CHECK_EQ(w.taken_in["settings.db"], "what is in settings.db");
        CHECK_EQ(w.taken_in["logbook.db"], "what is in logbook.db");
        CHECK(std::ranges::find(w.asked, json{{"at_radio", false}}) != w.asked.end());
        CHECK_EQ(read_file(networks() + "home.nmconnection"), wifi);
        CHECK(fs::status(networks() + "home.nmconnection").permissions() ==
              (fs::perms::owner_read | fs::perms::owner_write));
        CHECK_EQ(read_file(paths::data("messages/2.wav")), "voice");
        CHECK_EQ(std::distance(fs::directory_iterator(card()), {}), 2);  // one of how it was just before
    }
    World next;
    CHECK(until(next.loop, [&] { return !next.radio.tells.empty(); }, Millis(6000)));
    CHECK(next.radio.tells[0].starts_with("Everything from ") && next.radio.tells[0].ends_with(" is back."));
    CHECK(next.radio.tells[0].find(" 0") == std::string::npos);
    CHECK(next.kept.get("brought_back").is_null());  // said once
}

// Sound owns the folder of the messages, and Settings the one above it. System is root, so a link there
// mustn't lead it to a file of somebody else's.
void never_through_a_link() {
    const std::string elsewhere = place("/elsewhere"), messages = paths::data("messages");
    put(messages + "/2.wav", "voice");
    std::string id;
    {
        World w;
        w.save();
        id = w.files()[0]["id"];
    }
    put(elsewhere, "not yours");
    fs::remove(messages + "/2.wav");
    fs::create_symlink(elsewhere, messages + "/2.wav");
    fs::create_symlink(elsewhere, messages + "/2.wav.part");
    {
        World w;
        CHECK_EQ(w.bring_back(id, false), "restarts");
    }
    CHECK_EQ(read_file(elsewhere), "not yours");
    CHECK(!fs::is_symlink(messages + "/2.wav") && !fs::exists(fs::symlink_status(messages + "/2.wav.part")));
    CHECK_EQ(read_file(messages + "/2.wav"), "voice");

    fs::remove(elsewhere);
    fs::rename(messages, elsewhere);
    fs::create_directory_symlink(elsewhere, messages);
    put(elsewhere + "/2.wav", "not yours");
    bool written = true;
    try {
        write_file(messages + "/2.wav", "voice", 0600);
    } catch (const std::system_error&) {
        written = false;
    }
    CHECK(!written);
    CHECK_EQ(read_file(elsewhere + "/2.wav"), "not yours");
    fs::remove(messages);
    fs::remove_all(elsewhere);
}

json about(const std::string& version, const std::vector<TarFile>& parts) {
    json sums = json::object();
    for (const auto& [name, content] : parts) sums[name] = sha256(content);
    return {{"ox62", version}, {"time", 1798718400}, {"contents", {"settings"}}, {"parts", sums}};
}
std::string made(const std::string& version, std::vector<TarFile> parts) {
    parts.insert(parts.begin(), {"about.json", about(version, parts).dump()});
    return make_tar(parts);
}

void files_that_are_not_right() {
    put(card("new.backup"), made("1.0.1", {{"settings.db", "x"}}));
    std::string changed = made("1.0.0", {{"settings.db", "settings"}});
    changed.replace(changed.find("settings", 1536), 8, "SETTINGS");
    put(card("changed.backup"), changed);
    put(card("less.backup"),
        make_tar({{"about.json", about("1.0.0", {{"settings.db", "x"}, {"logbook.db", "x"}}).dump()},
                  {"settings.db", "x"}}));
    put(card("text.backup"), "Dear diary");
    put(card("odd.backup"), make_tar({{"about.json", R"({"ox62":5,"time":"x","contents":3,"parts":[]})"}}));
    put(place("/elsewhere"), made("1.0.0", {{"settings.db", "x"}}));
    fs::create_symlink(place("/elsewhere"), card("link.backup"));
    for (const char* folder : {"messages", "backup"}) fs::create_directories(paths::data(folder));
    fs::create_directories(networks());
    // Names that lead somewhere else, or that aren't what they say.
    put(card("names.backup"), made("1.0.0", {{"settings.db", "x"},
                                             {"networks/../../../../escaped.nmconnection", wifi},
                                             {"messages/../3.wav", "x"},
                                             {"networks/vpn.nmconnection", "[connection]\ntype=vpn\n"},
                                             {"/etc/shadow", "x"},
                                             {"networks/..", wifi}}));
    World w;
    CHECK(until(w.loop, [&] { return w.files().size() == 4; }));
    CHECK_EQ(w.bring_back("card/new.backup"), "This backup is from a newer OX62. Update first.");
    CHECK_EQ(w.bring_back("card/changed.backup"), "This file is damaged.");
    CHECK_EQ(w.bring_back("card/less.backup"), "This file is damaged.");
    for (const char* id :
         {"card/text.backup", "card/../../x.backup", "", "card/link.backup", "usb/new.backup"})
        CHECK_EQ(w.bring_back(id), "That backup isn't there any more.");
    CHECK(w.asked.empty() && w.restarts == 0);

    CHECK_EQ(w.bring_back("card/names.backup"), "restarts");
    size_t files = 0;
    for (const auto& entry : fs::recursive_directory_iterator(place("/")))
        files += entry.path().extension() == ".nmconnection" || entry.path().filename() == "3.wav" ||
                 entry.path().filename() == "shadow";
    CHECK_EQ(files, 0u);
}

void settings_says_no() {
    put(card("one.backup"), made("1.0.0", {{"settings.db", "x"}}));
    World w;
    w.refuse = "This file is damaged.";
    CHECK(until(w.loop, [&] { return w.files().size() == 1; }));
    CHECK_EQ(w.bring_back("card/one.backup"), "This file is damaged.");
    CHECK(w.restarts == 0 && w.kept.get("brought_back").is_null());
}

void no_restart_now() {
    put(card("one.backup"), made("1.0.0", {{"settings.db", "x"}}));
    World w;
    w.may_restart = false;
    CHECK_EQ(w.bring_back("card/one.backup"), "It's back when you have switched off and on.");
    CHECK(w.backup.list()["job"].is_null() && w.kept.get("brought_back").is_string());
}

void from_the_web_page() {
    World w;
    const auto add = [&](const std::string& name) {
        try {
            w.backup.add(name);
        } catch (const Refused& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    put(paths::run("web/upload"), made("1.0.0", {{"settings.db", "x"}}));
    CHECK_EQ(add("upload"), "");
    CHECK(until(w.loop, [&] { return w.files().size() == 1; }));
    CHECK_EQ(w.files()[0]["time"].get<int>(), 1798718400);
    CHECK(!fs::exists(paths::run("web/upload")));
    put(paths::run("web/upload"), "Dear diary");
    CHECK_EQ(add("upload"), "This file is damaged.");
    CHECK(!fs::exists(paths::run("web/upload")));
    for (const char* name : {"", "..", "../../secret", "none"}) CHECK_EQ(add(name), "This file is damaged.");
}
}  // namespace

int main() {
    for (const auto test : {tars, saving, to_a_stick, bringing_back, never_through_a_link,
                            files_that_are_not_right, settings_says_no, no_restart_now, from_the_web_page}) {
        new_root();
        fs::create_directories(place("/"));
        test();
    }
    return checks_failed();
}
