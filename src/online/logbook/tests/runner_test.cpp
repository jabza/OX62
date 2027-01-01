// That every contact goes to a site once and never twice, whatever happens on the way, and what is done about
// a login that isn't right. All four sites have to pass the same.
#include <unistd.h>

#include <atomic>

#include "../lotw/certificate.hpp"
#include "pretend.hpp"

using namespace ox::online;
using namespace ox::online::logbook;

namespace {
constexpr double began = 1798880000;  // 2027-01-02. The test's certificate isn't good any earlier
constexpr double day = 86400, minute = 60;

struct Here : World {
    explicit Here(double speed = 1200, const std::vector<std::string>& on = all_four)
        : World(speed, {{"me.call", "N0CALL"}}, began), book(std::make_unique<PretendUploads>(loop, time)) {
        for (const std::string& s : all_four) {
            settings.values["logbook." + s + ".on"] = std::ranges::count(on, s) > 0;
            settings.values["logbook." + s + ".confirmations"] = false;
            site.answer("/" + s, [this, s](const Asked& a) { return sites.answer(s, a); });
        }
        settings.values.update({{"logbook.auto_sync", true},
                                {"logbook.lotw.user", "n0call"},
                                {"logbook.eqsl.user", "N0CALL"},
                                {"logbook.eqsl.place", ""},
                                {"logbook.hamqth.user", ""}});
        settings.secrets = {
            {"logbook.lotw.certificate", certificate()}, {"logbook.lotw.password", "hunter2 lotw"},
            {"logbook.qrz.key", "0000-KEY-1111"},        {"logbook.eqsl.password", "hunter2 eqsl"},
            {"logbook.clublog.token", "token-of-mine"},  {"logbook.hamqth.password", ""}};
    }
    static std::string certificate() {
        static const std::string kept = Certificate::from_p12(file("old.p12"), "").kept();
        return kept;
    }
    void go() {
        screen.reset();
        begin(logbook_part);
        screen = std::make_unique<Person>(loop, "Online", "Display");
        CHECK(until([&] { return screen->them_there; }));
    }
    void pause(int ms) {
        until([] { return false; }, ms);
    }
    // All different ones, a minute apart.
    std::vector<int64_t> contacts(int n, const std::vector<std::string>& where = all_four,
                                  const json& more = json::object()) {
        std::vector<int64_t> ids;
        for (int i = 0; i < n; ++i) ids.push_back(book->add(more, where, began - 9 * day + 60 * made++));
        book->tell();
        return ids;
    }
    json of(const std::string& name) {
        const json now = screen->look("sites");
        for (const json& s : now["sites"])
            if (s["site"] == name) return s;
        CHECK(false);
        return {};
    }
    bool all_are(const std::string& name, const std::string& state, int n, int ms = 15'000) {
        const bool done = until([&] { return book->count(name, state) == n; }, ms);
        if (!done)
            std::printf("%s: %d of %d are %s\n", name.c_str(), book->count(name, state), n, state.c_str());
        return done;
    }
    PretendSites sites;
    std::unique_ptr<PretendUploads> book;
    std::unique_ptr<Person> screen;
    int made = 0;
};

const char* name_of(const std::string& site) {
    return site == "lotw" ? "LoTW" : site == "qrz" ? "QRZ" : site == "eqsl" ? "eQSL" : "Club Log";
}

// ---- All is well

void by_itself() {
    Here h;
    const auto ids = h.contacts(3);
    h.go();
    for (const std::string& s : all_four) {
        CHECK(h.all_are(s, "sent", 3));
        CHECK_EQ(h.sites.have(s), 3);
        for (const int64_t id : ids) CHECK_EQ(h.book->history[s][id], "sending sent ");
        CHECK_EQ(h.of(s)["state"], "working");
        for (const Asked& a : h.site.asked("/" + s))
            CHECK(a.whole.find("private") == std::string::npos);  // the comment and the note
    }
    CHECK(h.screen->look("sites")["synced"] > began);
    // Another one some time later, and nothing else with it.
    h.contacts(1);
    for (const std::string& s : all_four) CHECK(h.all_are(s, "sent", 4)), CHECK_EQ(h.sites.have(s), 4);
}

void hundreds() {
    Here h(20'000);
    h.contacts(150);
    h.go();
    for (const std::string& s : all_four)
        CHECK(h.all_are(s, "sent", 150, 30'000)), CHECK_EQ(h.sites.have(s), 150);
    CHECK_EQ(h.site.count("/lotw"), 1);
    CHECK_EQ(h.site.count("/qrz"), 150);
    CHECK_EQ(h.site.count("/eqsl"), 2);
    CHECK_EQ(h.site.count("/clublog"), 2);
}

// Only what is on, only with a login, and only by itself when that is wanted.
void nothing_unasked() {
    Here h(1200, {"qrz"});
    h.book->by_itself = false;
    h.settings.set({{"logbook.auto_sync", false}});
    h.contacts(2);
    h.go();
    h.pause(1000);
    for (const std::string& s : all_four) CHECK_EQ(h.site.count("/" + s), 0);
    CHECK_EQ(h.of("lotw")["state"], "off");
    CHECK_EQ(h.of("qrz")["state"], "working");
    CHECK_EQ(h.screen->change("sync"), "");
    CHECK(h.all_are("qrz", "sent", 2));
    CHECK(h.until([&] { return h.screen->look("sites")["syncing"] == false; }));
    for (const char* s : {"lotw", "eqsl", "clublog"}) CHECK_EQ(h.site.count("/" + std::string(s)), 0);

    h.settings.set({{"logbook.qrz.on", false}});
    CHECK_EQ(h.screen->change("sync"), "Turn on a site first.");
    h.network = false;
    h.settings.set({{"logbook.qrz.on", true}});
    CHECK_EQ(h.screen->change("sync"), "There's no internet.");
    h.network = true;
    for (const auto& [secret, words] : {std::pair{"qrz.key", "Add your API key from QRZ first."},
                                        {"lotw.certificate", "Add your certificate on the web page first."},
                                        {"eqsl.password", "Add your password from eQSL first."},
                                        {"clublog.token", "Add your token from Club Log first."}}) {
        const std::string s = std::string(secret).substr(0, std::string(secret).find('.'));
        h.settings.set({{"logbook." + s + ".on", true}});
        h.settings.secret("logbook." + std::string(secret), "");
        CHECK(h.until([&] { return h.of(s)["state"] == "missing"; }));
        CHECK_EQ(h.of(s)["message"], words);
        CHECK_EQ(h.screen->change("site_test", {{"site", s}}), words);
    }
    CHECK_EQ(h.screen->change("site_test", {{"site", "nobody"}}), "There's no such site.");
}

// Nobody is told that somebody else made a contact.
void other_callsigns() {
    Here h;
    const auto mine = h.contacts(1), others = h.contacts(2, all_four, {{"station_callsign", "M0ABC"}});
    h.site.answer("/clublog/api/v1/qso/batch", [&](const Asked& a) -> Answered {
        const bool other = a.whole.find("M0ABC") != std::string::npos;
        if (other) CHECK(a.whole.find("N0CALL\",\"datetime") == std::string::npos);  // never both in one
        return other ? Answered{403, R"({"error":{"code":"forbidden","message":"Not yours"}})"}
                     : h.sites.clublog(a);
    });
    h.site.answer("/qrz/api", [&](const Asked& a) -> Answered {
        return body_of(a).find("M0ABC") != std::string::npos
                   ? Answered{200, "RESULT=FAIL&REASON=wrong station_callsign for this logbook"}
                   : h.sites.qrz(a);
    });
    h.go();
    for (const std::string& s : all_four) {
        CHECK(h.all_are(s, "sent", 1));
        CHECK(h.until([&] { return !h.book->reason(s, others[1]).empty(); }));
        for (const int64_t id : others) {
            CHECK_EQ(h.book->state(s, id), "waiting");
            CHECK(h.book->reason(s, id).find("M0ABC") != std::string::npos);
        }
        CHECK_EQ(h.of(s)["state"], "working");
    }
    h.pause(500);
    // LoTW's certificate and eQSL's login say whose they are, and the others said it once.
    for (const char* s : {"lotw", "eqsl"})
        for (const Asked& a : h.site.asked("/" + std::string(s)))
            CHECK((s == std::string("lotw") ? unpacked(file_in(body_of(a))) : a.whole).find("M0ABC") ==
                  std::string::npos);
    const auto said = [&](const char* s) {
        int n = 0;
        for (const Asked& a : h.site.asked("/" + std::string(s)))
            n += a.whole.find("M0ABC") != std::string::npos;
        return n;
    };
    CHECK_EQ(said("qrz"), 1);
    CHECK_EQ(said("clublog"), 1);
    for (const int64_t id : others) CHECK(h.book->history["lotw"][id].find("sending") == std::string::npos);
}

// ---- What goes wrong

// The site has it, and its answer never comes.
void no_answer(const std::string& s) {
    Here h(6000, {s});
    bool lost = true;
    h.site.answer("/" + s, [&](const Asked& a) {
        Answered right = h.sites.answer(s, a);
        if (std::exchange(lost, false)) return Answered{200, "", "", 0, true};
        return right;
    });
    const int64_t id = h.contacts(1, {s})[0];
    h.go();
    CHECK(h.all_are(s, "unknown", 1));
    CHECK_EQ(h.book->reason(s, id),
             name_of(s) + std::string(" never answered. Look there whether it has this one."));
    CHECK_EQ(h.of(s)["state"], "no_answer");
    CHECK_EQ(h.of(s)["message"],
             name_of(s) + std::string(" doesn't answer as it should. OX62 tries again by itself."));
    if (s == "eqsl") {
        h.pause(1500);  // it can't be asked, so this is for the person to find out
        CHECK_EQ(h.book->state(s, id), "unknown");
    } else {
        CHECK(h.all_are(s, "sent", 1));
    }
    CHECK_EQ(h.sites.have(s), 1);
    // The next one goes, and the site is fine again.
    h.contacts(1, {s});
    CHECK(h.until([&] { return h.sites.have(s) == 2; }, 15'000));
    CHECK(h.until([&] { return h.of(s)["state"] == "working"; }));
}

// It has never got there, so it goes again when that is certain.
void not_arrived(const std::string& s) {
    for (const int status : {429, 503}) {
        Here h(s == "lotw" ? 60'000 : 12'000, {s});  // there it's only looked for a day later
        int no = 3;
        h.site.answer("/" + s, [&](const Asked& a) {
            return no-- > 0 ? Answered{status, "Not now", status == 429 ? "Retry-After: 20\r\n" : ""}
                            : h.sites.answer(s, a);
        });
        const int64_t id = h.contacts(1, {s})[0];
        h.go();
        CHECK(h.until([&] { return h.of(s)["state"] == "no_answer"; }));
        if (status == 429) CHECK_EQ(h.book->state(s, id), "waiting");  // turned away at the door
        if (status == 503) CHECK_EQ(h.book->state(s, id), "unknown");
        if (status == 503 && s == "eqsl") continue;
        CHECK(h.all_are(s, "sent", 1));
        CHECK_EQ(h.sites.have(s), 1);
        h.pause(100);
        CHECK(h.site.count("/" + s) < 10);
    }
}

// This program stops while the contact is on its way.
void stopped(const std::string& s) {
    Here h(6000, {s});
    std::atomic<bool> slow = true;
    h.site.answer("/" + s, [&](const Asked& a) {
        Answered right = h.sites.answer(s, a);
        if (slow) right.after_ms = 300;
        return right;
    });
    const int64_t id = h.contacts(1, {s})[0];
    h.go();
    CHECK(h.until([&] { return h.sites.have(s) == 1; }));
    h.end();
    slow = false;
    CHECK_EQ(h.book->history[s][id], "sending ");
    h.go();
    CHECK(h.until([&] { return h.book->history[s][id] != "sending "; }));
    if (s == "eqsl")
        CHECK_EQ(h.book->history[s][id], "sending unknown ");
    else
        CHECK(h.all_are(s, "sent", 1));
    h.pause(300);
    CHECK_EQ(h.sites.have(s), 1);
}

// The Logbook isn't there when the answer comes: then it's told later, and nothing is sent before.
void nobody_to_tell() {
    Here h(1200, {"qrz"});
    h.site.answer("/qrz", [&](const Asked& a) {
        Answered right = h.sites.qrz(a);
        right.after_ms = 300;
        return right;
    });
    h.contacts(2, {"qrz"});
    h.go();
    CHECK(h.until([&] { return h.sites.have("qrz") == 1; }));
    const auto queue = h.book->queue;
    const auto contacts = h.book->contacts;
    h.book.reset();
    h.pause(700);
    CHECK_EQ(h.sites.have("qrz"), 1);
    h.book = std::make_unique<PretendUploads>(h.loop, h.time);
    h.book->queue = queue;
    h.book->contacts = contacts;
    CHECK(h.all_are("qrz", "sent", 2));
    CHECK_EQ(h.sites.have("qrz"), 2);
}

// Once is enough: whoever goes on trying gets locked out.
void refused_login(const std::string& s) {
    Here h(12'000, {s});
    const std::string secret = "logbook." + s +
                               (s == "qrz"       ? ".key"
                                : s == "clublog" ? ".token"
                                                 : ".password");
    const std::string right = h.settings.secrets[secret];
    h.settings.secrets[secret] = "0000-BAD-KEY";
    if (s == "lotw")
        h.settings.values["logbook.lotw.confirmations"] = true;  // that's all it needs the login for
    const auto ids = h.contacts(3, {s});
    h.go();
    CHECK(h.until([&] { return h.of(s)["state"] == "refused"; }));
    const std::string message = h.of(s)["message"];
    CHECK(message.starts_with(name_of(s) + std::string(" refused the ")));
    const int asked = h.site.count("/" + s);
    CHECK_EQ(asked, s == "lotw" ? 2 : 1);
    h.pause(1000);  // more than three hours
    CHECK_EQ(h.site.count("/" + s), asked);
    // Nor after the next start.
    h.end();
    h.go();
    h.pause(300);
    CHECK_EQ(h.site.count("/" + s), asked);
    CHECK_EQ(h.of(s)["message"], message);
    if (s == "lotw") {
        CHECK(h.all_are(s, "sent", 3));  // the certificate was right
    } else {
        for (const int64_t id : ids) CHECK_EQ(h.book->state(s, id), "waiting");
        CHECK_EQ(h.sites.have(s), 0);
    }
    // Test says it again, and a working one starts it.
    CHECK_EQ(h.screen->change("site_test", {{"site", s}}), "");
    CHECK(h.until([&] { return h.of(s)["tested"].is_object(); }));
    CHECK_EQ(h.of(s)["tested"]["works"], false);
    CHECK_EQ(h.of(s)["tested"]["message"], message);
    h.settings.secret(secret, right);
    CHECK(h.until([&] { return h.of(s)["state"] == "working"; }));
    CHECK(h.all_are(s, "sent", 3));
    CHECK_EQ(h.sites.have(s), 3);
    CHECK_EQ(h.screen->change("site_test", {{"site", s}}), "");
    CHECK(h.until([&] { return h.of(s)["tested"].is_object(); }));
    CHECK_EQ(h.of(s)["tested"]["message"],
             s == "lotw" ? "It works. The certificate is good until 20 March 2035." : "It works.");
    CHECK_EQ(h.sites.have(s), 3);  // and nothing was sent to find out
}

// ---- Confirmations

void confirmed() {
    Here h(20'000, {"lotw"});
    h.settings.values["logbook.lotw.confirmations"] = true;
    std::atomic<bool> cut = true;
    h.site.answer("/lotw/lotwuser", [&](const Asked&) {
        std::string list =
            "ARRL Logbook of the World Status Report\n<PROGRAMID:4>LoTW\n<APP_LoTW_LASTQSL:19>2027-01-01 "
            "10:11:12\n"
            "<APP_LoTW_NUMREC:3>700\n<eoh>\n";
        for (int i = 0; i < 700; ++i)
            list += "<CALL:5>K1ABC\n<BAND:3>20M\n<MODE:3>FT8\n<QSO_DATE:8>20261231\n<TIME_ON:6>" +
                    std::to_string(100'000 + i % 60 * 100) + "\n<QSL_RCVD:1>Y\n<QSLRDATE:8>20270101\n<eor>\n";
        if (cut.exchange(false)) return Answered{200, list};  // without its end, and here the number is right
        return Answered{200, list + "<APP_LoTW_EOF>\n"};
    });
    h.go();
    auto& got = h.book->confirmed["lotw"];
    CHECK(h.until([&] { return got.size() == 700; }));
    CHECK_EQ(got[0], json({{"call", "K1ABC"},
                           {"band", "20m"},
                           {"mode", "FT8"},
                           {"submode", ""},
                           {"qso_date", "20261231"},
                           {"time_on", "1000"},
                           {"date", "20270101"}}));
    CHECK(h.until([&] { return h.of("lotw")["fetched"] > 0; }));
    const Fields first = form_in(h.site.asked("/lotw/lotwuser")[0].path);
    CHECK_EQ(first.at("qso_qslsince"), "1945-11-15");
    CHECK_EQ(first.at("login"), "n0call");
    // Once a day, and then only what is new.
    const double then = h.time.now();
    CHECK(h.until([&] { return h.site.count("/lotw/lotwuser") == 2; }, 20'000));
    CHECK(h.time.now() - then > day - 120 * minute);
    CHECK_EQ(form_in(h.site.asked("/lotw/lotwuser")[1].path).at("qso_qslsince"), "2027-01-01 10:11:12");
}

// A name or a password that a person types with "&" or "%" in it gets there as it is, and everything that is
// written on the way stays clean. The log is looked through at the very end.
void strange_password() {
    Here h(1200, {"lotw"});
    h.settings.values["logbook.lotw.confirmations"] = true;
    h.settings.secrets["logbook.lotw.password"] = "a&b=c%20d+e #\xc3\xa9";
    h.go();
    CHECK(h.until([&] { return h.site.count("/lotw/lotwuser") == 1; }));
    CHECK_EQ(form_in(h.site.asked("/lotw/lotwuser")[0].path).at("password"), "a&b=c%20d+e #\xc3\xa9");
}
}  // namespace

int main() {
    // What is logged goes to a file too, to look for secrets in it.
    Folder folder;
    const std::string log = folder.path + "/log";
    const int screen = dup(2);
    FILE* both = popen(("tee " + log + " >&2").c_str(), "w");
    dup2(fileno(both), 2);

    by_itself();
    hundreds();
    nothing_unasked();
    other_callsigns();
    for (const std::string& s : all_four) {
        no_answer(s);
        not_arrived(s);
        stopped(s);
        refused_login(s);
    }
    nobody_to_tell();
    confirmed();
    strange_password();

    dup2(screen, 2);
    pclose(both);
    std::ifstream in(log);
    const std::string all{std::istreambuf_iterator<char>(in), {}};
    CHECK(all.find("refused the") != std::string::npos);
    for (const char* secret : {"hunter2", "0000-", "token-of", "PRIVATE", "a&b", "a%26b"})
        CHECK(all.find(secret) == std::string::npos);
    return checks_failed();
}
