// The two programs together, the real Logbook and the real Online, with pretend sites: from a contact that
// somebody types to its confirmation.
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>

#include <atomic>

#include "common/base64.hpp"
#include "common/paths.hpp"
#include "pretend.hpp"

using namespace ox::online;
using namespace ox::online::logbook;

namespace {
class Program {
public:
    explicit Program(const char* path) {
        std::string name = path;
        char* arguments[] = {name.data(), nullptr};
        if (posix_spawn(&pid_, path, nullptr, nullptr, arguments, environ)) CHECK(false);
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
}  // namespace

int main() {
    fs::create_directories(fs::path(ox::paths::share("settings.json")).parent_path());
    fs::copy_file(OX62_LIST, ox::paths::share("settings.json"));
    ox::Loop loop;
    PretendSite site;
    PretendSites sites;
    std::atomic<bool> slow = false;
    for (const std::string& s : all_four)
        site.answer("/" + s, [&, s](const Asked& a) {
            Answered right = sites.answer(s, a);
            if (slow) right.after_ms = 500;
            return right;
        });
    setenv("OX62_ONLINE_TEST_PORT", std::to_string(site.port()).c_str(), 1);
    setenv("OX62_ONLINE_TEST_SPEED", "600", 1);
    Program logbook(OX62_SETTINGS);
    auto online = std::make_unique<Program>(OX62_ONLINE);

    Person me(loop, "Logbook", "Display");
    ox::Client settings(me.bus, "Settings"), sender(me.bus, "Online");
    bool there = false, settings_there = false;
    sender.on_presence([&](bool t) { there = t; });
    settings.on_presence([&](bool t) { settings_there = t; });
    const auto until = [&](auto fn, int ms = 15'000) { return wait_for(loop, ms, fn); };
    const auto press = [&](ox::Client& who, const std::string& what, const json& args = json::object()) {
        return who.wait(ox::Door::change, what, args).error;
    };
    CHECK(until([&] { return there && settings_there && me.them_there; }));

    json on{{"me.call", "N0CALL"},
            {"me.grid", "IO91WM"},
            {"logbook.lotw.user", "n0call"},
            {"logbook.eqsl.user", "N0CALL"}};
    for (const std::string& s : all_four) on["logbook." + s + ".on"] = true;
    CHECK_EQ(press(settings, "set", on), "");
    for (const auto& [name, value] : {std::pair{"lotw.password", "hunter2 lotw"},
                                      {"qrz.key", "0000-KEY-1111"},
                                      {"eqsl.password", "hunter2 eqsl"},
                                      {"clublog.token", "token-of-mine"}})
        CHECK_EQ(press(settings, "set_secret", {{"name", std::string("logbook.") + name}, {"value", value}}),
                 "");
    CHECK_EQ(
        press(sender, "certificate", {{"file", ox::base64(file("n0call.p12"))}, {"password", "made up"}}),
        "");

    // One of ours, and one from a holiday under another callsign.
    const double today = std::floor(static_cast<double>(std::time(nullptr)) / 86400) * 86400 - 86400;
    const auto type = [&](double at, const json& more = json::object()) {
        json c{{"call", "K1ABC"},
               {"at", static_cast<int64_t>(at)},
               {"hz", 14'074'000},
               {"mode", "FT4"},
               {"comment", "a private comment"}};
        c.update(more);
        const ox::Answer a = me.ask(ox::Door::change, "contact_add", c);
        CHECK_EQ(a.error, "");
        return a.value.at("id").get<int64_t>();
    };
    const int64_t mine = type(today + 3600), other = type(today + 7200, {{"station_callsign", "N0CALL/P"}});
    const auto at = [&](int64_t id, const std::string& s) -> json {
        const json c = me.look("contact", {{"id", id}});
        for (const json& one : c["sites"])
            if (one["site"] == s) return one;
        return {{"state", "nowhere"}};
    };
    const auto state = [&](int64_t id, const std::string& s) {
        return at(id, s)["state"].get<std::string>();
    };
    wait_for(loop, 1000, [] { return false; });
    for (const std::string& s : all_four)
        CHECK_EQ(state(mine, s), "waiting"), CHECK_EQ(sites.have(s), 0);  // not within an hour

    CHECK_EQ(press(sender, "sync"), "");
    for (const std::string& s : all_four) CHECK(until([&] { return state(mine, s) == "sent"; }));
    CHECK(until([&] { return state(other, "qrz") == "sent" && state(other, "clublog") == "sent"; }));
    CHECK(until([&] { return at(other, "lotw")["reason"] == "LoTW's certificate isn't for N0CALL/P."; }));
    CHECK(until([&] { return at(other, "eqsl")["reason"] == "Your login at eQSL isn't for N0CALL/P."; }));
    for (const std::string& s : all_four)
        for (const Asked& a : site.asked("/" + s)) CHECK(a.whole.find("private") == std::string::npos);

    // Online falls over while contacts are on their way. Everything there went once, and the Logbook says so.
    const int64_t third = type(today + 10'800);
    slow = true;
    const auto idle = [&] {
        return sender.wait(ox::Door::look, "sites").value.value("syncing", true) == false;
    };
    CHECK(until(idle));
    CHECK_EQ(press(sender, "sync"), "");
    CHECK(until([&] { return sites.have("clublog") + sites.have("qrz") + sites.have("lotw") > 5; }));
    online->end(SIGKILL);
    slow = false;
    CHECK(until([&] { return !there; }));
    online = std::make_unique<Program>(OX62_ONLINE);
    CHECK(until([&] { return there; }));
    wait_for(loop, 1500, [] { return false; });  // longer than an answer can take, on its clock
    for (const char* s : {"lotw", "qrz", "clublog"}) {
        CHECK(until(
            [&] {
                if (state(third, s) == "sent") return true;
                press(sender, "sync");
                wait_for(loop, 300, [] { return false; });
                return false;
            },
            25'000));
        CHECK_EQ(sites.have(s), s == std::string("lotw") ? 2 : 3);
    }
    CHECK(sites.have("eqsl") <= 2);

    // The other station has confirmed.
    site.answer("/lotw/lotwuser", [&](const Asked&) {
        char day[16];
        const time_t t = static_cast<time_t>(today);
        std::strftime(day, sizeof day, "%Y%m%d", std::gmtime(&t));
        return Answered{200,
                        "LoTW\n<APP_LoTW_LASTQSL:19>2027-01-01 "
                        "10:11:12\n<eoh>\n<CALL:5>K1ABC\n<BAND:3>20M\n<MODE:3>FT4\n<QSO_DATE:8>" +
                            std::string(day) + "\n<TIME_ON:6>010000\n<QSL_RCVD:1>Y\n<QSLRDATE:8>" + day +
                            "\n<eor>\n<APP_LoTW_EOF>\n"};
    });
    CHECK(until(idle));
    press(sender, "sync");
    CHECK(until([&] { return state(mine, "lotw") == "confirmed"; }));
    CHECK_EQ(state(third, "lotw"), "sent");

    // A log of 1.2 MB, as the web page hands it on, in parts that end anywhere. Nothing of it goes to a site.
    std::string log = "An old log <ADIF_VER:5>3.1.8 <EOH>\n";
    for (int i = 0; i < 6000; ++i) {
        const int minute = i % 1440;
        char when[16];
        std::snprintf(when, sizeof when, "%02d%02d", minute / 60, minute % 60);
        log += "<CALL:5>M0ABC <BAND:3>40m <MODE:2>CW <QSO_DATE:8>2015010" + std::to_string(1 + i / 1440) +
               " <TIME_ON:4>" + when + " <NAME:6:S>J\xc3\xb6rg <COMMENT:90>" + std::string(90, 'x') +
               " <EOR>\n";
    }
    json got;
    for (size_t from = 0;;) {
        const std::string part = log.substr(from, 400'001);
        const ox::Answer a =
            me.ask(ox::Door::change, "import_adif",
                   {{"base64", ox::base64(part)}, {"from", from}, {"more", log.size() - from - part.size()}});
        if (!CHECK_EQ(a.error, "")) break;
        got = a.value;
        if (got["next"].is_null()) break;
        from = got["next"];
    }
    CHECK_EQ(got.value("added", 0), 6000);
    CHECK_EQ(me.look("contacts")["total"], 6003);
    std::string out;
    int parts = 0;
    for (json next; parts == 0 || !next.is_null(); ++parts) {
        json args = json::object();
        if (!next.is_null()) args["from"] = next;
        const json a = me.ask(ox::Door::change, "export_adif", args).value;
        out += a.at("text").get<std::string>();
        next = a.at("next");
        if (!CHECK(parts < 10)) break;
    }
    CHECK_EQ(contacts_in(out).size(), 6003u);
    CHECK(until(idle));
    press(sender, "sync");
    CHECK(until(idle));
    CHECK_EQ(sites.have("qrz"), 3);

    CHECK_EQ(online->end(SIGTERM), 0);
    CHECK_EQ(logbook.end(SIGTERM), 0);
    return checks_failed();
}
