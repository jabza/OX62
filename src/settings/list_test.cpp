// data/settings.json itself, and what the service makes of it.
#include <set>

#include "help_test.hpp"

using namespace ox;

namespace {
namespace fs = std::filesystem;
const fs::path top = fs::path(OX62_LIST).parent_path().parent_path();
std::set<std::string> names, shown;

void check_entry(const json& e, bool on_a_page) {
    const std::string where = e.value("name", e.value("label", "?"));
    const auto must = [&](bool ok, const char* what) {
        if (!ok) check_that(false, (where + " " + what).c_str(), OX62_LIST, 0);
    };
    static const std::set<std::string> kinds{"switch", "slider", "list", "text", "action", "info", "submenu"};
    const std::string help = e.at("help"), label = e.at("label");
    must(!label.empty() && letters(label) <= 21, "has no label that fits");
    must(!help.empty() && letters(help) <= 60, "has no help that fits");
    must(help.back() != '.', "has a full stop after its help");
    if (e.value("same", false)) return shown.insert(e.at("name")), void();
    const std::string kind = e.at("kind");
    must(kinds.count(kind) > 0, "is of no known kind");
    must(names.insert(e.at("name")).second, "is there twice");
    if (kind == "slider") {
        must(e.at("min") < e.at("max") && e.at("step") > 0, "has no range");
        const double steps = (e["start"].get<double>() - e["min"].get<double>()) / e["step"].get<double>();
        must(std::abs(steps - std::round(steps)) < 1e-6, "can't be turned back to where it starts");
    }
    if (kind == "list") {
        std::set<json> values;
        for (const auto& c : e.at("choices")) {
            must(values.insert(c.at("value")).second, "has a choice twice");
            must(!c.at("label").get<std::string>().empty(), "has a choice without a word");
        }
        must(values.size() > 1 || e.contains("more") || e.contains("hidden_until"), "has nothing to choose");
    }
    if (kind == "action") must(e.contains("do") || e.contains("opens"), "does nothing");
    if (e.contains("do"))
        must(e["do"].contains("service") && e["do"].contains("door") && e["do"]["door"] != "send",
             "asks for something it can't have");
    if (kind == "submenu") must(!e.at("inside").empty(), "is empty");
    if (on_a_page) must(e.contains("page") == e.contains("group") || !e.contains("page"), "is on no page");
    if (e.contains("inside"))
        for (const auto& i : e["inside"]) check_entry(i, false);
}

// All a service is written in, or nothing when there's no such service yet.
std::string code_of(std::string service) {
    for (char& c : service) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    std::string all;
    if (!fs::is_directory(top / "src" / service)) return all;
    for (const auto& file : fs::recursive_directory_iterator(top / "src" / service)) {
        const std::string name = file.path().filename();
        const bool a_test = file.path().string().find("/tests/") != std::string::npos;
        if (name.ends_with(".cpp") && !name.ends_with("_test.cpp") && !a_test) all += contents(file.path());
    }
    return all;
}

// A program, or a part of one, that has this name.
bool is_built(const std::string& what) {
    for (const auto& file : fs::recursive_directory_iterator(top / "src"))
        if (const fs::path p = file.path();
            p.extension() == ".cpp" && (p.stem() == what || p.parent_path().stem() == what))
            return true;
    return false;
}

// A row on the screen can do what it says. The others wait behind hidden_until for what isn't built yet, and
// no longer than that.
void check_built(const json& e) {
    const std::string name = e.value("name", "?");
    const auto must = [&](bool ok, const std::string& what) {
        if (!ok) check_that(false, (name + " " + what).c_str(), OX62_LIST, 0);
    };
    const auto offers = [](const std::string& service, const std::string& what) {
        return code_of(service).find("\"" + what + "\"") != std::string::npos;
    };
    if (const std::string later = e.value("hidden_until", ""); !later.empty()) {
        must(!is_built(later), "is hidden, and " + later + " is there");
        // Display is ready to draw some things before anybody finds them.
        if (e.contains("owner") && e["owner"] != "Display")
            must(!offers(e["owner"], name), "is hidden, and its service uses it");
        if (e.contains("do") && e["do"]["action"] == later)
            must(!offers(e["do"]["service"], later), "is hidden, and its service can do it");
        return;
    }
    if (e.contains("owner")) must(!code_of(e["owner"]).empty(), "belongs to a service that isn't built");
    for (const auto& [field, asks] : {std::pair("look", "what"), {"more", "what"}, {"do", "action"}})
        if (e.contains(field))
            must(offers(e[field].at("service"), e[field].at(asks)), "asks for what no service has");
    for (const json& inside : e.value("inside", json::array())) check_built(inside);
}

void test_the_file() {
    const json file = the_list();
    for (const auto& e : file) check_entry(e, true);
    for (const auto& e : file)
        if (e.contains("page")) check_built(e);
    for (const auto& name : shown) check_that(names.count(name), ("no " + name).c_str(), OX62_LIST, 0);
    // Birdies is an app, and not in Settings as well.
    CHECK(file.dump().find("birdie_search") == std::string::npos);
    // What the owner asked for by name.
    const std::string text = file.dump();
    CHECK(text.find("\"Freq. line\"") != std::string::npos);
    CHECK(text.find("Red line") == std::string::npos);
    const List list(file);
    CHECK_EQ(list.at("system.language").at("hidden_until"), json("second_language"));
    CHECK_EQ(refusal([&] { list.check("display.meter_style", "needle"); }), "");
    CHECK_EQ(refusal([&] { list.check("display.meter_style", "bars"); }), "");
    // MCP changes these through Radio while it borrows, so nothing that can transmit may be among them.
    for (const auto& [name, e] : list.all())
        if (e.value("receive", false))
            check_that(name.starts_with("radio."), (name + " isn't about receiving").c_str(), OX62_LIST, 0);
    // Whatever lets the radio send more is changed at the radio.
    CHECK_EQ(list.at("transmit.rx_only").at("at_radio"), json("off"));
    CHECK_EQ(list.at("transmit.rx_only").at("start"), json(true));
    CHECK_EQ(list.at("transmit.allowed").at("at_radio"), json(true));
    // The hand that is on the key at the radio counts on it.
    CHECK_EQ(list.at("morse.trainer").value("at_radio", json()), json("off"));
    CHECK_EQ(list.at("web.transmit").at("at_radio"), json(true));
    CHECK_EQ(list.at("web.transmit").at("start"), json("off"));
    // What can be on or off and has more inside reads the same everywhere: its first row inside is that
    // switch.
    for (const auto& e : file) {
        if (e.value("kind", "") != "switch" || !e.contains("inside")) continue;
        const json& first = e["inside"][0];
        check_that(first.value("same", false) && first["name"] == e["name"] && first["help"] == e["help"],
                   (e["label"].get<std::string>() + " has another first row").c_str(), OX62_LIST, 0);
    }
    // Holding KEY opens Morse key, and what kind of key it is comes first there.
    for (const auto& e : file)
        if (e.value("name", "") == "morse.menu") CHECK_EQ(e.at("inside")[0].value("name", ""), "morse.key");
    CHECK_EQ(list.at("display.mark_morse").at("start"), json(true));
    CHECK_EQ(list.at("radio.step_voice_hz").at("start"), json(100));
    CHECK_EQ(list.at("radio.step_am_hz").at("start"), json(5000));
}

// A new setting belongs to the person alone, until somebody writes `by` beside it. Only the web page may
// change it without anyone having thought about that. So where a mistake lets the radio send more, or lets
// somebody in, the list has to say.
void test_everything_is_decided() {
    const List list(the_list());
    for (const auto& [name, e] : list.all()) {
        const auto must = [&, &name = name](bool ok, const char* what) {
            if (!ok) check_that(false, (name + " " + what).c_str(), OX62_LIST, 0);
        };
        const bool sends = name.starts_with("transmit.") || name.starts_with("transverter.");
        const bool lets_in =
            name.starts_with("web.") || name.starts_with("mcp.") || name.starts_with("tunnel.");
        if (sends || lets_in)
            must(e.contains("at_radio"), "doesn't say whether the web page may change it: at_radio");
        const auto by = list.by(name);
        // A program on the USB cable is at the radio too.
        const bool only_there = e.value("at_radio", json(false)) != false;
        must(!only_there || by.empty() || by == std::vector<std::string>{"ox62-usb"},
             "is for whoever is at the radio, and has a `by`");
        must(!only_there || !list.secret(name), "is a secret, and set_secret doesn't look at at_radio");
        must(by.empty() || !(lets_in || name.starts_with("me.")),
             "is nobody's but the person's, and has a `by`");
        for (const auto& user : by) {
            must(user.starts_with("ox62-"), "has a `by` that is no service's user");
            must(user != "ox62-display" && user != "ox62-web",
                 "names Display or Web, which may change it anyway");
            must(user != "ox62-mcp", "lets MCP change it, which has no Change door");
            must(!sends || user == "ox62-usb", "is about sending, and only the USB cable may change that");
        }
    }
    // What lets the radio send more, or by itself, is changed at the radio. The transverter moves where it
    // sends.
    for (const char* name : {"transmit.max_watts", "transmit.digital_max_watts", "transmit.vox",
                             "transmit.vox_sensitivity", "transverter.1.on", "transverter.2.shift_hz"})
        check_that(list.at(name).at("at_radio") == true, name, OX62_LIST, 0);
    // Whoever has the file has the passwords, and the web server can read every backup.
    CHECK_EQ(list.at("system.backup_passwords").at("at_radio"), json(true));
}

// The five pages are those of the tables in DESIGN.md: each setting once, in the same order.
void test_the_pages() {
    std::vector<std::string> wanted, there;
    std::ifstream design(top / "DESIGN.md");
    std::string line, page, group;
    while (std::getline(design, line) && line != "### What's in Settings") {
    }
    while (std::getline(design, line) && line.find("stock's other settings") == std::string::npos) {
        if (line.starts_with("**")) page = line.substr(2, line.find("**", 2) - 2);
        if (!line.starts_with("| ") || line.starts_with("| Group |")) continue;
        // The first two columns. "Wi-Fi ›" has more inside.
        const size_t second = line.find(" |", 1), third = line.find(" |", second + 2);
        if (const std::string first = line.substr(1, second - 1); first.size() > 1) group = first.substr(1);
        std::string label = line.substr(second + 3, third - second - 3);
        if (const size_t arrow = label.find(" ›"); arrow != std::string::npos) label.resize(arrow);
        wanted.push_back(page + ", " + group + ", " + label);
    }
    for (const auto& e : the_list())
        if (e.contains("page"))
            there.push_back(e["page"].get<std::string>() + ", " + e["group"].get<std::string>() + ", " +
                            e["label"].get<std::string>());
    CHECK(wanted.size() > 30);
    CHECK_EQ(json(there), json(wanted));
}

void test_values() {
    const List list(the_list());
    // A new radio can't send yet, and nothing that a dog or a television could set off is on after switching
    // on.
    CHECK_EQ(list.at("transmit.rx_only")["start"], json(true));
    CHECK(!list.kept("transmit.vox"));
    const auto no = [&](const char* name, const json& value) {
        return refusal([&] { list.check(name, value); });
    };
    CHECK_EQ(no("radio.volume", 101), "Volume goes from 0 to 100.");
    CHECK_EQ(no("radio.volume", 100), "");
    CHECK(!no("radio.volume", 5.5).empty());
    CHECK(!no("radio.volume", "5").empty());
    CHECK(!no("radio.volume", nullptr).empty());
    CHECK(!no("radio.volume", json::array({5})).empty());
    CHECK(!no("radio.volume", 1e300).empty());
    CHECK(!no("radio.volume", std::nan("")).empty());
    CHECK(!no("transmit.rx_only", 1).empty());
    CHECK(!no("radio.agc", "sideways").empty());
    CHECK(!no("radio.agc", 0).empty());
    CHECK(!no("no.such", 0).empty());
    CHECK_EQ(list.check("radio.volume", 5.0).dump(), "5");

    CHECK_EQ(list.check("me.call", " n0call "), json("N0CALL"));
    CHECK_EQ(no("me.call", "N0 CALL"), "Callsign isn't right. Letters and digits.");
    CHECK(!no("me.call", "N0CALLN0CALL").empty());
    CHECK(!no("me.call", "N0CALL\n").empty());
    CHECK_EQ(list.check("me.grid", "io91wm"), json("IO91WM"));
    CHECK(!no("me.grid", "ZZ99").empty());
    // Letters are counted, not bytes.
    CHECK_EQ(no("me.name",
                "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9"
                "\xc3\xa9\xc3\xa9"),
             "");
    CHECK(!no("hotspot.password", "short").empty());
    // A network's name has 32 bytes at most.
    CHECK_EQ(no("hotspot.name", "My radio, no. 1!"), "");
    CHECK_EQ(no("hotspot.name", "Caf\xc3\xa9"), "Name isn't right. What your phone sees, without accents.");
    for (const char* good :
         {"", "192.168.1.77", "192.168.1.77/24", "10.0.0.1/8", "10.0.0.1/1", "10.0.0.1/32"})
        check_that(no("network.ip", good).empty(), good, OX62_LIST, 0);
    for (const char* bad :
         {"192.168.1", "192.168.1.256", "10.0.0.1/0", "10.0.0.1/33", "10.0.0.1/", "10.0.0.1/08"})
        check_that(!no("network.ip", bad).empty(), bad, OX62_LIST, 0);
    // One of those that a service adds, as it's kept.
    CHECK_EQ(list.check("clock.zone", " Europe/London "), json("Europe/London"));
    CHECK(!no("clock.zone", "../../etc/passwd").empty());
    // The longest text there is, and far too long.
    CHECK_EQ(no("tunnel.key", std::string(4096, 'a')), "");
    CHECK(!no("tunnel.key", std::string(1'000'000, 'a')).empty());
}

void test_together() {
    const List list(the_list());
    json values = json::object();
    for (const auto& [name, e] : list.all()) values[name] = e.value("start", json());
    const auto no = [&](const json& changed) {
        json after = values;
        after.update(changed);
        return refusal([&] { list.check_together(after, changed); });
    };
    for (const auto& [name, e] : list.all()) {
        if (!e.contains("below")) continue;
        const json high = values.at(e["below"].get<std::string>());
        CHECK_EQ(no({{name, high}}), "The low edge has to stay below the high edge.");
        CHECK_EQ(no({{e["below"], values.at(name)}}), "The low edge has to stay below the high edge.");
        CHECK_EQ(no({{name, values.at(name)}}), "");
    }
    CHECK_EQ(no({{"transverter.1.on", true}}), "");
    CHECK_EQ(no({{"transverter.2.on", true}}), "Fill in From, To and Shift first.");
    CHECK_EQ(no({{"transverter.1.on", true}, {"transverter.1.shift_hz", 1'000'000}}),
             "The radio itself can't tune there.");
    CHECK_EQ(no({{"transverter.1.on", true},
                 {"transverter.2.on", true},
                 {"transverter.2.from_hz", 145'000'000},
                 {"transverter.2.to_hz", 147'000'000},
                 {"transverter.2.shift_hz", 117'000'000}}),
             "The two overlap.");
}

void test_a_wrong_file() {
    const auto fails = [](json file) {
        try {
            List list(file);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    const json good = {{"name", "a.b"}, {"label", "A"}, {"help", "B"}, {"kind", "switch"}, {"start", true}};
    json wrong = good;
    wrong["start"] = 1;
    CHECK(!fails({good}));
    CHECK(fails({wrong}));
    CHECK(fails({good, good}));
}
}  // namespace

int main() {
    test_the_file();
    test_everything_is_decided();
    test_the_pages();
    test_values();
    test_together();
    test_a_wrong_file();
    return checks_failed();
}
