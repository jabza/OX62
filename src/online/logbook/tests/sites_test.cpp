// How each site is asked and what is made of its answers, right ones and any others. Who sends what and when
// is in runner_test.cpp.
#include "../lotw/certificate.hpp"
#include "../site.hpp"
#include "online/tests/hurt.hpp"
#include "pretend.hpp"

using namespace ox::online;
using namespace ox::online::logbook;

namespace {
using Site = logbook::Site;           // fetch/ has one too
constexpr double began = 1798880000;  // 2027-01-02, 08:53 UTC

struct Here : World {
    explicit Here(double speed = 36'000) : World(speed, {{"me.call", "N0CALL"}}, began) {
        settings.values.update({{"logbook.lotw.user", "n0call"},
                                {"logbook.eqsl.user", "n0call"},
                                {"logbook.eqsl.place", "Home"},
                                {"logbook.hamqth.user", "N0CALL"}});
        settings.secrets = {{"logbook.lotw.certificate", Certificate::from_p12(file("old.p12"), "").kept()},
                            {"logbook.lotw.password", "hunter2 lotw"},
                            {"logbook.qrz.key", "0000-KEY-1111"},
                            {"logbook.eqsl.password", "hunter2 eqsl"},
                            {"logbook.clublog.token", "token-of-mine"},
                            {"logbook.hamqth.password", "hunter2 hamqth"}};
        bus = std::make_unique<ox::Bus>(loop);
        online = std::make_unique<Online>(*bus, around());
        logins = std::make_unique<Logins>(*online, [this](const std::string&) {
            for (Site* s : {lotw.get(), qrz.get(), eqsl.get(), clublog.get()})
                if (s) s->login_changed();
        });
        lotw = lotw_site(*online, *logins);
        qrz = qrz_site(*online, *logins);
        eqsl = eqsl_site(*online, *logins);
        clublog = clublog_site(*online, *logins);
        CHECK(until(
            [&] { return logins->known() && !online->settings().get("me.call", std::string()).empty(); }));
    }
    static Contact contact(int64_t id, const json& more = json::object()) {
        json row{{"id", id},
                 {"at", 1798747200 + id * 60},
                 {"told", 1798747200},
                 {"call", "K1ABC"},
                 {"qso_date", "20261231"},
                 {"time_on", "20" + std::to_string(10 + id) + "00"},
                 {"band", "20m"},
                 {"freq", "14.074000"},
                 {"mode", "MFSK"},
                 {"submode", "FT4"},
                 {"rst_sent", "-10"},
                 {"station_callsign", "N0CALL"},
                 {"my_gridsquare", "IO91WM"},
                 {"gridsquare", "FN42"}};
        row.update(more);
        return contact_from(row);
    }
    // "sent refused:why again", or what was wrong with all of it.
    std::string send(Site& s, int n = 1, const json& more = json::object()) {
        std::vector<Contact> all;
        for (int i = 1; i <= n; ++i) all.push_back(contact(i, more));
        return send(s, all);
    }
    std::string send(Site& s, const std::vector<Contact>& all) {
        ready(s);
        std::optional<Sent> got;
        s.send(all, [&](const Sent& x) { got = x; });
        if (!CHECK(until([&] { return got.has_value(); }))) return "";
        if (got->went != Went::done) {
            const char* words[] = {"done", "refused", "nothing", "not known"};
            return words[static_cast<int>(got->went)] + std::string(": ") + got->message;
        }
        CHECK_EQ(got->results.size(), all.size());
        std::string text;
        for (const Result& r : got->results) {
            const char* words[] = {"sent", "refused", "waiting", "again"};
            text +=
                (text.empty() ? "" : " ") + std::string(words[r.state]) + (r.why.empty() ? "" : ":" + r.why);
        }
        return text;
    }
    std::string test(Site& s) {
        ready(s);
        std::optional<Tested> got;
        s.test([&](const Tested& x) { got = x; });
        CHECK(until([&] { return got.has_value(); }));
        return (got->works ? "works " : "no ") + got->message;
    }
    // The confirmed ones, and what is said for the next time.
    std::pair<json, std::string> fetch(Site& s, const std::string& since = "") {
        ready(s);
        std::optional<Fetched> got;
        s.fetch(since, [&](const Fetched& x) { got = x; });
        CHECK(until([&] { return got.has_value(); }));
        if (got->went != Went::done) return {got->message, ""};
        json all = json::array();
        while (const auto c = got->next())
            all.push_back(c->call + " " + c->band + " " + c->date + " " + c->time + " " + c->on);
        return {all, got->since};
    }
    There look_for(Site& s, const Contact& c) {
        ready(s);
        std::optional<There> got;
        s.look_for(c, [&](There x) { got = x; });
        CHECK(until([&] { return got.has_value(); }));
        return *got;
    }
    // After a bad answer it's left alone for a while.
    void ready(Site& s) {
        CHECK(until([&] { return online->fetcher().free_at(s.id()) <= time.now(); }));
    }
    void says(const std::string& name, const std::string& body, int status = 200) {
        site.answer("/" + name, [=](const Asked&) { return Answered{status, body}; });
    }
    std::string last(const std::string& begins) const {
        const auto all = site.asked(begins);
        return all.empty() ? "" : all.back().whole;
    }
    ~Here() {
        lotw.reset(), qrz.reset(), eqsl.reset(), clublog.reset(), logins.reset();
        end();
    }
    std::unique_ptr<Logins> logins;
    std::unique_ptr<Site> lotw, qrz, eqsl, clublog;
};

// Some of the ways an answer can be hurt, as each needs a question of its own.
std::vector<std::string> hurt_ones(const std::string& right) {
    std::vector<std::string> all, some;
    hurt(right, [&](const std::string& s) { all.push_back(s); });
    for (size_t i = 0; i < all.size(); i += i < 14 ? 1 : 1 + all.size() / 60) some.push_back(all[i]);
    return some;
}

// ---- LoTW

void lotw() {
    Here h;
    h.says("lotw/lotw/upload", "<html><!-- .UPL. accepted --><!-- .UPLMESSAGE. File queued --></html>");
    CHECK_EQ(h.send(*h.lotw, 2), "sent sent");
    CHECK_EQ(h.send(*h.lotw, {h.contact(1), h.contact(2, {{"call", "1Q0ABC"}})}),
             "sent refused:LoTW doesn't take a callsign like this.");
    const Asked a = h.site.asked("/lotw/lotw/upload").back();
    const std::string log = unpacked(file_in(body_of(a)));
    CHECK(log.starts_with("<TQSL_IDENT:") && log.substr(0, 60).find("OX62/") != std::string::npos);
    CHECK(log.find("<GRIDSQUARE:6>IO91WM\n") != std::string::npos);
    CHECK_EQ(PretendSites::contacts_in_tq8(log).size(), 1u);
    CHECK(a.whole.find("n0call") == std::string::npos && a.whole.find("hunter2") == std::string::npos);
    const int asked = h.site.count("/lotw");
    CHECK_EQ(h.send(*h.lotw, 1, {{"mode", "NOSUCH"}, {"submode", ""}}),
             "refused:LoTW doesn't know this mode.");
    CHECK_EQ(h.site.count("/lotw"), asked);  // nothing was left to send

    h.says("lotw/lotw/upload",
           "<html><!-- .UPL. rejected --><!-- .UPLMESSAGE. Certificate hunter2 lotw was revoked --></html>");
    CHECK_EQ(h.send(*h.lotw), "refused: LoTW didn't take it: Certificate ... was revoked");
    h.says("lotw/lotw/upload", "<html>Down for maintenance</html>");
    CHECK_EQ(h.send(*h.lotw), "not known: LoTW doesn't answer as it should.");
    for (const std::string& s : hurt_ones("<html><!-- .UPL. accepted --></html>")) {
        h.says("lotw/lotw/upload", s);
        const std::string got = h.send(*h.lotw);
        CHECK(got == "sent" || got.starts_with("not known") || got.starts_with("refused: LoTW didn't"));
    }

    CHECK_EQ(h.lotw->not_ours(h.contact(1)), "");
    CHECK_EQ(h.lotw->not_ours(h.contact(1, {{"station_callsign", "N0CALL/P"}})),
             "LoTW's certificate isn't for N0CALL/P.");
    CHECK_EQ(h.lotw->not_ours(h.contact(1, {{"qso_date", "19991231"}})),
             "LoTW's certificate is for contacts from 1 January 2000.");
    CHECK_EQ(h.lotw->not_ours(h.contact(1, {{"qso_date", "20360101"}})),
             "LoTW's certificate is for contacts until 31 December 2035.");
    CHECK(h.lotw->group(h.contact(1)) != h.lotw->group(h.contact(1, {{"my_gridsquare", "JO20"}})));
}

void lotw_lists() {
    Here h;
    const std::string
        top =
            "ARRL Logbook of the World Status Report\n<PROGRAMID:4>LoTW\n<APP_LoTW_LASTQSL:19>2026-12-31 "
            "20:21:22\n"
            "<APP_LoTW_NUMREC:1>2\n<eoh>\n",
        one =
            "<CALL:5>K1ABC\n<BAND:3>20M\n<MODE:3>FT4\n<QSO_DATE:8>20261231\n<TIME_ON:6>201100\n<QSL_RCVD:1>"
            "Y\n"
            "<QSLRDATE:8>20261231\n<eor>\n",
        not_yet =
            "<CALL:5>M0ABC\n<BAND:3>20M\n<QSO_DATE:8>20261231\n<TIME_ON:6>201100\n<QSL_RCVD:1>N\n<eor>\n";
    h.says("lotw/lotwuser", top + one + not_yet + "<APP_LoTW_EOF>\n");
    auto [all, since] = h.fetch(*h.lotw);
    CHECK_EQ(all, json::array({"K1ABC 20m 20261231 2011 20261231"}));
    CHECK_EQ(since, "2026-12-31 20:21:22");
    // A day that hasn't come would be asked from then on, and nothing would ever be confirmed again.
    std::string ahead = top;
    ahead.replace(ahead.find("2026-12-31"), 4, "2096");
    h.says("lotw/lotwuser", ahead + one + not_yet);
    CHECK_EQ(h.fetch(*h.lotw, "2026-12-30").second, "2026-12-30");
    h.says("lotw/lotwuser", top + one + not_yet);  // whole by the number at its top
    CHECK_EQ(h.fetch(*h.lotw).first.size(), 1u);
    h.says("lotw/lotwuser", top + one);
    CHECK_EQ(h.fetch(*h.lotw).first, "LoTW doesn't answer as it should.");
    h.says("lotw/lotwuser", "<html>Username/password incorrect</html>");
    CHECK_EQ(h.fetch(*h.lotw).first, "LoTW refused the username or the password.");
    CHECK_EQ(h.test(*h.lotw), "no LoTW refused the username or the password.");
    h.says("lotw/lotwuser", top + "<APP_LoTW_EOF>\n");
    CHECK_EQ(h.test(*h.lotw), "works The certificate is good until 20 March 2035.");
    // The password is in the address, so it doesn't go to wherever the site points.
    h.site.answer("/lotw/lotwuser",
                  [&](const Asked&) { return Answered{302, "", "Location: /elsewhere\r\n"}; });
    CHECK_EQ(h.fetch(*h.lotw).first, "LoTW doesn't answer as it should.");
    CHECK_EQ(h.site.count("/elsewhere"), 0);
    for (const std::string& s : hurt_ones(top + one + not_yet + "<APP_LoTW_EOF>\n")) {
        h.says("lotw/lotwuser", s);
        CHECK(h.fetch(*h.lotw).first.size() <= 2);
    }

    const Contact lost = h.contact(1);
    h.says("lotw/lotwuser", top + one + "<APP_LoTW_EOF>\n");
    CHECK(h.look_for(*h.lotw, lost) == There::yes);
    const Fields asked = form_in(h.site.asked("/lotw/lotwuser").back().path);
    CHECK_EQ(asked.at("qso_callsign") + asked.at("qso_startdate") + asked.at("qso_enddate"),
             "K1ABC2026-12-312026-12-31");
    CHECK(h.look_for(*h.lotw, h.contact(2)) == There::no);
    Contact just_now = h.contact(2);
    just_now.told = static_cast<int64_t>(h.time.now());
    CHECK(h.look_for(*h.lotw, just_now) == There::not_known);  // it can take LoTW a day
    h.says("lotw/lotwuser", "", 503);
    CHECK(h.look_for(*h.lotw, lost) == There::no_answer);
}

// ---- QRZ

void qrz() {
    Here h;
    const auto answers = [&](const std::string& body, const std::string& want, int line) {
        h.says("qrz", body);
        check_equal(h.send(*h.qrz), want, body.c_str(), __FILE__, line);
    };
    answers("RESULT=OK&LOGID=130877825&COUNT=1", "sent", __LINE__);
    const Fields asked = form_in(body_of(h.site.asked("/qrz/api").back()));
    CHECK_EQ(asked.at("KEY") + " " + asked.at("ACTION"), "0000-KEY-1111 INSERT");
    CHECK_EQ(
        asked.at("ADIF"),
        "<CALL:5>K1ABC <QSO_DATE:8>20261231 <TIME_ON:6>201100 <BAND:3>20m <FREQ:9>14.074000 <MODE:4>MFSK "
        "<SUBMODE:3>FT4 <RST_SENT:3>-10 <GRIDSQUARE:4>FN42 <STATION_CALLSIGN:6>N0CALL "
        "<MY_GRIDSQUARE:6>IO91WM <EOR>\n");
    answers("RESULT=REPLACE&LOGID=1&COUNT=1", "sent", __LINE__);
    answers("STATUS=FAIL&RESULT=FAIL&REASON=Unable to add QSO to database: duplicate&COUNT=0", "sent",
            __LINE__);
    answers("RESULT=FAIL&REASON=Unknown+mode+%3CMFSK%3E&COUNT=0", "refused:Unknown mode <MFSK>", __LINE__);
    answers("RESULT=FAIL&REASON=bad thing with 0000-KEY-1111", "refused:bad thing with ...", __LINE__);
    answers("RESULT=FAIL", "refused:QRZ doesn't say why.", __LINE__);
    const std::string no =
        "refused: QRZ refused the key. Is it the right one, and is your subscription paid?";
    answers("RESULT=AUTH&REASON=invalid api key 0000-KEY-1111", no, __LINE__);
    answers("RESULT=FAIL&REASON=user does not have a valid QRZ subscription", no, __LINE__);
    answers("<html>Down</html>", "not known: QRZ doesn't answer as it should.", __LINE__);
    answers("", "not known: QRZ doesn't answer as it should.", __LINE__);
    for (const std::string& s : hurt_ones("RESULT=FAIL&REASON=Unknown+mode&COUNT=0")) {
        h.says("qrz", s);
        CHECK(h.send(*h.qrz).size() < 250);
    }

    h.says("qrz", "RESULT=OK&DATA=COUNT%3A7");
    CHECK_EQ(h.test(*h.qrz), "works ");
    CHECK_EQ(form_in(body_of(h.site.asked("/qrz/api").back())).at("ACTION"), "STATUS");
    h.says("qrz", "RESULT=AUTH&REASON=invalid api key");
    CHECK(h.test(*h.qrz).starts_with("no QRZ refused the key."));

    // This contact's own callsign isn't the logbook's. Others go on.
    h.says("qrz", "RESULT=FAIL&REASON=wrong station_callsign");
    CHECK_EQ(h.send(*h.qrz, 1, {{"station_callsign", "N0CALL/P"}}), "waiting:QRZ's key isn't for N0CALL/P.");
    CHECK_EQ(h.qrz->not_ours(h.contact(1, {{"station_callsign", "N0CALL/P"}})),
             "QRZ's key isn't for N0CALL/P.");
    CHECK_EQ(h.qrz->not_ours(h.contact(1)), "");
    h.qrz->login_changed();
    CHECK_EQ(h.qrz->not_ours(h.contact(1, {{"station_callsign", "N0CALL/P"}})), "");
}

std::string qrz_row(int number, const char* status = "C") {
    return "&lt;call:5&gt;K1ABC&lt;band:3&gt;20m&lt;qso_date:8&gt;20261231&lt;time_on:4&gt;2011&lt;app_"
           "qrzlog_logid:" +
           std::to_string(std::to_string(number).size()) + "&gt;" + std::to_string(number) +
           "&lt;app_qrzlog_status:1&gt;" + status + "&lt;app_qrzlog_qsldate:8&gt;20270101&lt;eor&gt;\n";
}
void qrz_lists() {
    Here h;
    // In pages, each from where the last one ended.
    h.site.answer("/qrz", [](const Asked& a) {
        const std::string option = form_in(body_of(a)).at("OPTION");
        const int after = std::stoi(option.substr(option.find("AFTERLOGID:") + 11));
        std::string rows;
        const int first = std::max(1, after);  // "greater than or equal", whatever its name says
        for (int n = first; n <= 600 && n < first + 250; ++n) rows += qrz_row(n);
        return Answered{200, "RESULT=OK&COUNT=250&ADIF=" + rows};
    });
    auto [all, since] = h.fetch(*h.qrz);
    CHECK_EQ(all.size(), 600u);
    CHECK_EQ(all[0], "K1ABC 20m 20261231 2011 20270101");
    CHECK_EQ(since, "2027-01-02");
    CHECK_EQ(h.site.count("/qrz"), 3);
    h.says("qrz", "RESULT=FAIL&COUNT=0&REASON=no log entries found");
    CHECK_EQ(h.fetch(*h.qrz, "2027-01-02").first, json::array());
    CHECK_EQ(form_in(body_of(h.site.asked("/qrz/api").back())).at("OPTION"),
             "TYPE:ADIF,STATUS:CONFIRMED,MODSINCE:2027-01-02,MAX:250,AFTERLOGID:0");
    h.says("qrz", "RESULT=OK&COUNT=2&ADIF=" + qrz_row(1, "N") + qrz_row(2));
    CHECK_EQ(h.fetch(*h.qrz).first.size(), 1u);
    // A site that says the same page again and again.
    std::string page;
    for (int i = 0; i < 250; ++i) page += qrz_row(5);
    h.says("qrz", "RESULT=OK&COUNT=250&ADIF=" + page);
    const int before = h.site.count("/qrz");
    CHECK_EQ(h.fetch(*h.qrz).first.size(), 500u);
    CHECK_EQ(h.site.count("/qrz"), before + 2);
    for (const std::string& s : hurt_ones("RESULT=OK&COUNT=2&ADIF=" + qrz_row(1) + qrz_row(2))) {
        h.says("qrz", s);
        CHECK(h.fetch(*h.qrz).first.size() <= 4);
    }
    h.says("qrz", "RESULT=OK&COUNT=1&ADIF=" + qrz_row(1));
    CHECK(h.look_for(*h.qrz, h.contact(1)) == There::yes);
    CHECK(h.look_for(*h.qrz, h.contact(2)) == There::no);
    h.says("qrz", "RESULT=FAIL&REASON=something odd");
    CHECK(h.look_for(*h.qrz, h.contact(1)) == There::not_known);
}

void qrz_made_to_take_long() {
    Here h;
    // Codes and nothing else. No part of Online goes on while it's read.
    std::string codes;
    for (int i = 0; i < 200'000; ++i) codes += "&amp;lt;";
    h.says("qrz", "RESULT=OK&COUNT=1&ADIF=" + codes);
    const auto begun = std::chrono::steady_clock::now();
    CHECK_EQ(h.fetch(*h.qrz).first, json::array());
    CHECK(std::chrono::steady_clock::now() - begun < std::chrono::seconds(3));
    std::string names = "RESULT=OK";
    for (int i = 0; i < 40'000; ++i) names += "&ADIF=&REASON=x";
    h.says("qrz", names);
    const auto again = std::chrono::steady_clock::now();
    CHECK_EQ(h.fetch(*h.qrz).first, json::array());
    CHECK(std::chrono::steady_clock::now() - again < std::chrono::seconds(3));
    // Full pages for ever, of which each goes a single step on and none is confirmed.
    h.site.answer("/qrz", [](const Asked& a) {
        const std::string option = form_in(body_of(a)).at("OPTION");
        const int after = std::stoi(option.substr(option.find("AFTERLOGID:") + 11));
        std::string rows = qrz_row(after, "N");
        for (int i = 1; i < 250; ++i) rows += "&lt;call:1&gt;x&lt;eor&gt;";
        return Answered{200, "RESULT=OK&COUNT=250&ADIF=" + rows};
    });
    CHECK_EQ(h.fetch(*h.qrz).first, json::array());
}

// ---- eQSL

void eqsl() {
    Here h;
    const auto answers = [&](const std::string& body, const std::string& want, int n, int line) {
        h.says("eqsl", body);
        check_equal(h.send(*h.eqsl, n), want, body.c_str(), __FILE__, line);
        h.eqsl->login_changed();
    };
    answers("<HTML>Information: From: N0CALL To: K1ABC<BR>\r\nResult: 1 out of 1 records added<BR></HTML>",
            "sent", 1, __LINE__);
    const std::string body = body_of(h.site.asked("/eqsl").back());
    for (const char* part :
         {"name=\"EQSL_USER\"\r\n\r\nn0call\r\n", "name=\"EQSL_PSWD\"\r\n\r\nhunter2 eqsl\r\n",
          "name=\"Filename\"; filename=\"ox62.adi\"", "<APP_EQSL_QTH_NICKNAME:4>Home <CALL:5>K1ABC "})
        check_that(body.find(part) != std::string::npos, part, __FILE__, __LINE__);
    CHECK_EQ(h.site.asked("/eqsl").back().path, "/eqsl/qslcard/ImportADIF.cfm");  // and no password in there
    answers("Warning: Y=2026 M=12 D=31 Bad record: Duplicate<BR>Result: 0 out of 1 records added", "sent", 1,
            __LINE__);
    answers("Warning: Y=2026 M=12 D=31 Bad record: Bad mode<BR>Result: 0 out of 1 records added",
            "refused:bad record: bad mode", 1, __LINE__);
    answers("Result: 0 out of 1 records added", "not known: eQSL doesn't answer as it should.", 1, __LINE__);
    answers("Result: 3 out of 3 records added", "sent sent sent", 3, __LINE__);
    answers("Warning: Y=2026 M=12 D=31 Bad record: Duplicate<BR>Result: 2 out of 3 records added",
            "sent sent sent", 3, __LINE__);
    // It doesn't say which of the day's three it was, so each goes alone.
    answers("Warning: Y=2026 M=12 D=31 Bad record: Bad mode<BR>Result: 2 out of 3 records added",
            "again again again", 3, __LINE__);
    h.says("eqsl", "Warning: Y=2026 M=12 D=31 Bad record: Bad mode<BR>Result: 2 out of 3 records added");
    CHECK_EQ(h.send(*h.eqsl, {h.contact(1, {{"qso_date", "20261230"}}), h.contact(2),
                              h.contact(3, {{"qso_date", "20261229"}})}),
             "sent refused:bad record: bad mode sent");
    const std::string no = "refused: eQSL refused the username or the password.";
    answers("<html>Error: No match on eQSL_User/eQSL_Pswd</html>", no, 1, __LINE__);
    answers("<html>Error: Multiple accounts match eQSL_User/eQSL_Pswd. Specify QTH Nickname</html>",
            "refused: eQSL has more than one place for you. Type the name of the right one.", 1, __LINE__);
    answers("<html>Our system is down</html>", "nothing: eQSL doesn't answer as it should.", 1, __LINE__);
    answers("<html></html>", "not known: eQSL doesn't answer as it should.", 1, __LINE__);
    for (const std::string& s :
         hurt_ones("Warning: Y=2026 M=12 D=31 Bad record: Bad mode<BR>Result: 2 out of 3 records added")) {
        h.says("eqsl", s);
        CHECK(h.send(*h.eqsl, 3).size() < 400);
        h.eqsl->login_changed();
    }
    h.says("eqsl", "<html>Error: Bad callsign<BR>Result: 0 out of 1 records added</html>");
    CHECK_EQ(h.test(*h.eqsl), "works ");
    CHECK_EQ(contacts_in(file_in(body_of(h.site.asked("/eqsl").back()))).size(),
             0u);  // nobody was in contact
    h.says("eqsl", "<html>Error: No match on eQSL_User/eQSL_Pswd</html>");
    CHECK_EQ(h.test(*h.eqsl), "no eQSL refused the username or the password.");
    CHECK_EQ(h.eqsl->not_ours(h.contact(1)), "");  // whichever way it's typed
    CHECK_EQ(h.eqsl->not_ours(h.contact(1, {{"station_callsign", "N0CALL/P"}})),
             "Your login at eQSL isn't for N0CALL/P.");
}

void eqsl_lists() {
    Here h;
    const std::string
        page =
            "<html>Your ADIF log file has been built<BR><A HREF=\"../downloadedfiles/AB12.adi\">.ADI "
            "file</A></html>",
        cards =
            "Received eQSLs\n<EOH>\n<CALL:5>K1ABC<QSO_DATE:8>20261231<TIME_ON:4>2011<BAND:3>20M<MODE:3>FT4"
            "<EQSL_QSLRDATE:8>20270101<EOR>\n<CALL:5>M0ABC<QSO_DATE:8>20261231<TIME_ON:4>2011<BAND:3>20M<APP_"
            "EQSL_SWL:1>Y<EOR>\n";
    h.says("eqsl/qslcard/DownloadInBox.cfm", page);
    h.says("eqsl/downloadedfiles/AB12.adi", cards);
    auto [all, since] = h.fetch(*h.eqsl, "202612010000");
    CHECK_EQ(all, json::array({"K1ABC 20m 20261231 2011 20270101"}));  // the other one only listened
    CHECK(since.starts_with("20270102"));
    const Fields asked = form_in(h.site.asked("/eqsl/qslcard")[0].path);
    CHECK_EQ(asked.at("UserName") + asked.at("Password") + asked.at("RcvdSince") + asked.at("QTHNickname"),
             "n0callhunter2 eqsl202612010000Home");
    for (const char* elsewhere :
         {"https://example.org/a.adi", "//example.org/a.adi", "../../a.adi", "a.adi?x=1", "a.exe", ""}) {
        h.says("eqsl/qslcard/DownloadInBox.cfm",
               "Your ADIF log file has been built<A HREF=\"" + std::string(elsewhere) + "\">x</A>");
        CHECK_EQ(h.fetch(*h.eqsl).first, "eQSL doesn't answer as it should.");
    }
    CHECK_EQ(h.site.count("/eqsl/"), 8);  // and none of these was asked for
    h.says("eqsl/qslcard/DownloadInBox.cfm", "<html>You have no log entries</html>");
    CHECK_EQ(h.fetch(*h.eqsl).first, json::array());
    h.says("eqsl/qslcard/DownloadInBox.cfm", "<html>Error: No such Username/Password found</html>");
    CHECK_EQ(h.fetch(*h.eqsl).first, "eQSL refused the username or the password.");
    for (const std::string& s : hurt_ones(page)) {
        h.says("eqsl/qslcard/DownloadInBox.cfm", s);
        h.fetch(*h.eqsl);
    }
    h.says("eqsl/qslcard/DownloadInBox.cfm", page);
    for (const std::string& s : hurt_ones(cards)) {
        h.says("eqsl/downloadedfiles/AB12.adi", s);
        h.fetch(*h.eqsl);
    }
    CHECK(h.look_for(*h.eqsl, h.contact(1)) == There::not_known);
}

// ---- All of them

// What they say is kept, and shown to everybody. They may say a login back in any way.
void no_login_in_a_reason() {
    Here h;
    const auto new_secret = [&](const char* name, const std::string& secret) {
        h.settings.secret(std::string("logbook.") + name, secret);
        CHECK(h.until([&] { return h.logins->get(name) == secret; }));
    };
    new_secret("eqsl.password", "Hunter2 & Eqsl");
    h.says("eqsl",
           "Warning: Y=2026 M=12 D=31 Bad record: Hunter2 & Eqsl<BR>Result: 0 out of 1 records added");
    CHECK_EQ(h.send(*h.eqsl), "refused:bad record: ...");
    h.says("eqsl",
           "Warning: Y=2026 M=12 D=31 Bad record: EQSL_PSWD=Hunter2%20%26%20Eqsl<BR>Result: 0 out of 1 "
           "records added");
    CHECK_EQ(h.send(*h.eqsl), "refused:bad record: eqsl_pswd=...");
    // Where the sentence is cut off, nothing of it is left either.
    const std::string long_one(115, 'x');
    h.says("qrz", "RESULT=FAIL&REASON=" + long_one + " 0000-KEY-1111");
    CHECK_EQ(h.send(*h.qrz), "refused:" + long_one + " ...");
    h.says("clublog", R"({"results":[{"status":"error","message":")" + long_one + R"( token-of-mine"}]})");
    CHECK_EQ(h.send(*h.clublog), "refused:" + long_one + " ...");
    h.says("clublog", R"({"error":{"message":")" + long_one + R"( TOKEN-of-mine"}})", 422);
    CHECK_EQ(h.send(*h.clublog), "refused:" + long_one + " ...");
    const std::string longer(145, 'x');
    h.says("lotw/lotw/upload",
           "<html><!-- .UPL. rejected --><!-- .UPLMESSAGE. " + longer + " hunter2 lotw --></html>");
    CHECK_EQ(h.send(*h.lotw), "refused: LoTW didn't take it: " + longer + " ...");
    // The same password with something after it at another site.
    new_secret("eqsl.password", "hunter2");
    h.says("lotw/lotw/upload", "<html><!-- .UPL. rejected --><!-- .UPLMESSAGE. bad hunter2 lotw --></html>");
    CHECK_EQ(h.send(*h.lotw), "refused: LoTW didn't take it: bad ...");
}

// ---- Club Log

void clublog() {
    Here h;
    const auto answers = [&](int status, const std::string& body, const std::string& want, int n, int line) {
        h.says("clublog", body, status);
        check_equal(h.send(*h.clublog, n), want, body.c_str(), __FILE__, line);
        h.clublog->login_changed();
    };
    answers(200, R"({"results":[{"status":"created","qsoid":1},{"status":"duplicate","qsoid":2}]})",
            "sent sent", 2, __LINE__);
    const Asked asked = h.site.asked("/clublog").back();
    CHECK_EQ(asked.path, "/clublog/api/v1/qso/batch");
    CHECK(asked.whole.find("User-Agent: OX62/") != std::string::npos &&
          asked.whole.find(" (N0CALL)\r\n") != std::string::npos);
    CHECK(asked.whole.find("Authorization: Bearer token-of-mine\r\n") != std::string::npos);
    CHECK_EQ(json::parse(body_of(asked))["qsos"][0], json({{"call", "N0CALL"},
                                                           {"dxcall", "K1ABC"},
                                                           {"datetime", "2026-12-31T20:11:00Z"},
                                                           {"band", "20m"},
                                                           {"mode", "MFSK"},
                                                           {"submode", "FT4"},
                                                           {"freq", "14.074000"},
                                                           {"rst_sent", "-10"},
                                                           {"grid", "FN42"}}));
    answers(200, R"({"results":[{"status":"error","message":"Bad band token-of-mine"}]})",
            "refused:Bad band ...", 1, __LINE__);
    answers(200, R"({"results":[{"status":"created","message":"Entry dropped: bad date"}]})",
            "refused:Entry dropped: bad date", 1, __LINE__);
    answers(200, R"({"results":[{"status":"created"}]})", "not known: Club Log doesn't answer as it should.",
            2, __LINE__);
    answers(200, R"({"results":[{"status":"created","test_mode":true}]})",
            "refused: That's a token for trying out: Club Log keeps nothing that is sent with it.", 1,
            __LINE__);
    answers(401, R"({"error":{"code":"unauthorized"}})", "refused: Club Log refused the token.", 1, __LINE__);
    answers(403, "{}",
            "waiting:Your account at Club Log isn't for N0CALL. waiting:Your account at Club Log isn't for "
            "N0CALL.",
            2, __LINE__);
    answers(422, R"({"error":{"message":"Bad mode"}})", "again again", 2, __LINE__);
    answers(422, R"({"error":{"message":"Bad mode"}})", "refused:Bad mode", 1, __LINE__);
    answers(422, "nonsense", "refused:Club Log doesn't say why.", 1, __LINE__);
    answers(429, "{}", "nothing: Club Log doesn't answer as it should.", 1, __LINE__);
    const std::string right =
        R"({"results":[{"status":"created","qsoid":1,"message":"ok"},{"status":"duplicate"}]})";
    for (const std::string& s : hurt_ones(right)) {
        h.says("clublog", s);
        CHECK(h.send(*h.clublog, 2).size() < 400);
    }
    hurt_values(json::parse(right), [&](const std::string& s) {
        h.says("clublog", s);
        CHECK(h.send(*h.clublog, 2).size() < 400);
    });
    h.says("clublog", R"({"requests":3})");
    CHECK_EQ(h.test(*h.clublog), "works ");
    h.says("clublog", "{}", 401);
    CHECK_EQ(h.test(*h.clublog), "no Club Log refused the token.");
}

void clublog_lists() {
    Here h;
    h.site.answer("/clublog/api/v1/logs/N0CALL/matches", [](const Asked& a) -> Answered {
        const bool second = form_in(a.path).contains("cursor");
        const json row{{"dxcall", second ? "M0ABC" : "K1ABC"},
                       {"datetime", "2026-12-31T20:11:00Z"},
                       {"band", "20m"},
                       {"mode", "DATA"}};
        return {200, json{{"matches", {row}}, {"next_cursor", second ? json() : json("a b&c")}}.dump()};
    });
    auto [all, since] = h.fetch(*h.clublog);
    CHECK_EQ(all, json::array({"K1ABC 20m 20261231 2011 ", "M0ABC 20m 20261231 2011 "}));
    CHECK_EQ(since, "2027-01-02");
    CHECK_EQ(form_in(h.site.asked("/clublog")[1].path).at("cursor"), "a b&c");
    // For ever the same page, and then none at all.
    h.says("clublog/api/v1/logs/N0CALL/matches", R"({"matches":[],"next_cursor":"same"})");
    CHECK_EQ(h.fetch(*h.clublog, "2027-01-02").first, json::array());
    CHECK_EQ(form_in(h.site.asked("/clublog").back().path).at("since"), "2027-01-02");
    // Two pages that point at each other.
    h.site.answer("/clublog/api/v1/logs/N0CALL/matches", [](const Asked& a) -> Answered {
        const Fields f = form_in(a.path);
        const bool second = f.contains("cursor") && f.at("cursor") == "one";
        return {200, json{{"matches", json::array()}, {"next_cursor", second ? "two" : "one"}}.dump()};
    });
    CHECK_EQ(h.fetch(*h.clublog).first, json::array());
    h.says("clublog/api/v1/logs/N0CALL/matches", "{}", 403);
    CHECK_EQ(h.fetch(*h.clublog).first, json::array());
    h.says("clublog/api/v1/logs/N0CALL/matches", "{}", 401);
    CHECK_EQ(h.fetch(*h.clublog).first, "Club Log refused the token.");
    const std::string right =
        R"({"matches":[{"dxcall":"K1ABC","datetime":"2026-12-31T20:11:00Z","band":20,"mode":"CW"}]})";
    hurt_values(json::parse(right), [&](const std::string& s) {
        h.says("clublog/api/v1/logs/N0CALL/matches", s);
        CHECK(h.fetch(*h.clublog).first.size() <= 1);
    });

    h.says("clublog", R"({"qsos":[{"qsoid":5}]})");
    CHECK(h.look_for(*h.clublog, h.contact(1)) == There::yes);
    const json filter = json::parse(body_of(h.site.asked("/clublog").back()))["filters"][0];
    CHECK_EQ(filter, json({{"dxcall", "K1ABC"},
                           {"band", "20m"},
                           {"from", "2026-12-31T20:00:00Z"},
                           {"to", "2026-12-31T20:02:00Z"}}));
    h.says("clublog", R"({"qsos":[]})");
    CHECK(h.look_for(*h.clublog, h.contact(1)) == There::no);
    h.says("clublog", R"({"results":[{"error":"bad filter"}]})");
    CHECK(h.look_for(*h.clublog, h.contact(1)) == There::not_known);
}
}  // namespace

int main() {
    lotw();
    lotw_lists();
    qrz();
    qrz_lists();
    qrz_made_to_take_long();
    eqsl();
    eqsl_lists();
    no_login_in_a_reason();
    clublog();
    clublog_lists();
    return checks_failed();
}
