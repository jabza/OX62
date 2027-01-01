// The certificate that the web page brings, and names and places from HamQTH, as the others meet them.
#include <atomic>

#include "common/base64.hpp"
#include "pretend.hpp"

using namespace ox::online;
using namespace ox::online::logbook;

namespace {
constexpr double began = 1798880000, day = 86400;  // from 2027-01-02

struct Here : World {
    explicit Here(double speed = 6000, double from = began)
        : World(speed, {{"me.call", "N0CALL"}}, from), book(loop, time) {
        settings.values.update({{"logbook.lotw.on", true},
                                {"logbook.lotw.confirmations", false},
                                {"logbook.lotw.user", ""},
                                {"logbook.hamqth.user", "N0CALL"}});
        settings.secrets = {{"logbook.lotw.certificate", ""}, {"logbook.hamqth.password", "hunter2"}};
        site.answer("/hamqth_names/api/v2/login", [this](const Asked& a) -> Answered {
            const json login = json::parse(body_of(a), nullptr, false);
            if (login != json{{"callsign", "N0CALL"}, {"password", "hunter2"}})
                return {401, R"({"message":"Wrong password"})"};
            return {200, json{{"token", "token-" + std::to_string(++tokens)}, {"expiresIn", 3600}}.dump()};
        });
        site.answer("/hamqth_names/api/v2/callbook/", [this](const Asked& a) -> Answered {
            if (a.whole.find("Authorization: Bearer token-" + std::to_string(good) + "\r\n") ==
                std::string::npos)
                return {401, "{}"};
            const std::string call = a.path.substr(30, a.path.find('?') - 30);
            if (call != "K1ABC") return {404, R"({"message":"not found"})"};
            return {200, R"({"callsign":"K1ABC","nick":"Anna","qth":"Boston","location":{"grid":"FN42aa"}})"};
        });
    }
    void go() {
        screen.reset();
        begin(logbook_part);
        screen = std::make_unique<Person>(loop, "Online", "Display");
        CHECK(until([&] { return screen->them_there; }));
        CHECK(until([&] { return screen->change("sync") != "Try again in a moment."; }));
    }
    json who(const std::string& call) { return screen->look("callbook", {{"call", call}}); }
    int asked() const { return site.count("/hamqth_names/api/v2/callbook"); }
    int logins() const { return site.count("/hamqth_names/api/v2/login"); }
    void pause(int ms) {
        until([] { return false; }, ms);
    }
    PretendUploads book;
    std::unique_ptr<Person> screen;
    std::atomic<int> tokens = 0, good = 1;
};

void names() {
    Here h;
    h.go();
    CHECK_EQ(h.asked() + h.logins(), 0);  // nobody has typed anything
    CHECK_EQ(h.who("K1ABC"), json::object());
    const json anna{{"name", "Anna"}, {"qth", "Boston"}, {"grid", "FN42aa"}};
    CHECK(h.until([&] { return h.who("K1ABC") == anna; }));
    CHECK_EQ(h.who("F/K1ABC/P"), json({{"name", "Anna"}, {"qth", ""}, {"grid", ""}}));  // on holiday
    CHECK_EQ(h.asked(), 1);
    CHECK_EQ(h.site.asked("/hamqth_names/api/v2/callbook")[0].path,
             "/hamqth_names/api/v2/callbook/K1ABC?app=OX62");
    // One that it doesn't know is asked for once in a day.
    for (int i = 0; i < 5; ++i) CHECK_EQ(h.who("M0ABC"), json::object()), h.pause(50);
    CHECK_EQ(h.asked(), 2);
    for (const char* odd : {"", "K", "1", "<b>", "../login", "ABCDEF", "K1ABC?x"})
        CHECK_EQ(h.who(odd), json::object());
    h.pause(100);
    CHECK_EQ(h.asked(), 2);
    // Known for good, also without the internet.
    h.end();
    h.network = false;
    h.go();
    CHECK_EQ(h.who("K1ABC"), anna);
    h.network = true;
    // An hour later it needs another login, and sees to that itself.
    h.good = 2;
    CHECK_EQ(h.who("DL1ABC"), json::object());
    CHECK(h.until([&] { return h.asked() == 3; }));
    CHECK_EQ(h.logins(), 2);
    CHECK_EQ(h.screen->look("sites")["callbook"], "");

    Person mcp(h.loop, "Online", "Mcp");
    CHECK_EQ(mcp.ask(ox::Door::look, "callbook", {{"call", "K1ABC"}}).error,
             "MCP can't do this. It's for the person who uses the radio.");
    CHECK_EQ(mcp.ask(ox::Door::change, "sync", ox::json::object()).error,
             "MCP can't do this. It's for the person who uses the radio.");
}

// A token that ends early is asked for again, but only once.
void early_end() {
    Here h;
    h.good = 2;
    h.go();
    h.who("K1ABC");
    CHECK(h.until([&] { return h.who("K1ABC") != json::object(); }));
    CHECK_EQ(h.logins(), 2);
    h.good = 99;
    h.who("M0ABC");
    CHECK(h.until([&] {
        return h.screen->look("sites")["callbook"] == "HamQTH refused the username or the password.";
    }));
    const int asked = h.asked(), logins = h.logins();
    for (const char* call : {"DL1ABC", "M0ABC", "K1ABC/P"}) h.who(call), h.pause(50);
    CHECK_EQ(h.asked(), asked);
    CHECK_EQ(h.logins(), logins);
}

void wrong_password() {
    Here h;
    h.settings.secrets["logbook.hamqth.password"] = "nonsense";
    h.go();
    h.who("K1ABC");
    CHECK(h.until([&] {
        return h.screen->look("sites")["callbook"] == "HamQTH refused the username or the password.";
    }));
    for (int i = 0; i < 5; ++i) h.who("M0ABC"), h.who("K1ABC"), h.pause(50);
    CHECK_EQ(h.logins(), 1);
    CHECK_EQ(h.asked(), 0);
    h.settings.secret("logbook.hamqth.password", "hunter2");
    CHECK(h.until([&] { return h.who("K1ABC") != json::object(); }));
    CHECK_EQ(h.screen->look("sites")["callbook"], "");
    // Without a login nobody is asked anything.
    h.settings.secret("logbook.hamqth.password", "");
    CHECK(h.until([&] { return !h.online->settings().get("me.call", std::string()).empty(); }));
    h.pause(100);
    const int asked = h.asked() + h.logins();
    h.who("DL1ABC");
    h.pause(200);
    CHECK_EQ(h.asked() + h.logins(), asked);
}

json certificate() {
    Here h;
    h.site.answer("/lotw/lotw/upload", "<!-- .UPL. accepted -->");
    h.book.add(json::object(), {"lotw"}, began - day);
    h.go();
    const auto lotw = [&] { return h.screen->look("sites")["sites"][0]; };
    CHECK_EQ(lotw()["state"], "missing");
    const auto bring = [&](const json& args) { return h.screen->change("certificate", args); };
    const std::string p12 = ox::base64(file("n0call.p12")),
                      no = "That isn't a certificate file. It ends in .p12.";
    CHECK_EQ(bring({{"file", p12}, {"password", "wrong"}}), "That isn't the password of this file.");
    CHECK_EQ(bring({{"file", "not base64!"}}), no);
    CHECK_EQ(bring({{"file", ox::base64("not a file")}}), no);
    CHECK_EQ(bring({{"file", std::string(200'000, 'A')}}), no);
    CHECK_EQ(h.settings.secrets["logbook.lotw.certificate"], "");
    const auto a = h.screen->ask(ox::Door::change, "certificate", {{"file", p12}, {"password", "made up"}});
    CHECK_EQ(a.value,
             json({{"call", "N0CALL"}, {"from", "20000101"}, {"until", "20351231"}, {"ends", 2057985800}}));
    CHECK(h.until([&] { return lotw()["state"] == "working"; }));
    CHECK(h.until([&] { return h.book.count("lotw", "sent") == 1; }));
    CHECK(h.screen->look("sites").dump().find("PRIVATE") == std::string::npos);
    return h.settings.secrets;
}

void ended_certificate(const json& secrets) {
    Here h(6000, 2058000000);
    h.settings.secrets = secrets;
    h.go();
    CHECK_EQ(
        h.screen->change("certificate", {{"file", ox::base64(file("n0call.p12"))}, {"password", "made up"}}),
        "This certificate has ended. Ask LoTW for a new one.");
    CHECK_EQ(h.screen->look("sites")["sites"][0]["message"],
             "Your certificate ended on 20 March 2035. Ask LoTW for a new one.");
}
}  // namespace

int main() {
    names();
    early_end();
    wrong_password();
    ended_certificate(certificate());
    return checks_failed();
}
