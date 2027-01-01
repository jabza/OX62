#pragma once
// The Logbook as Online meets it, and what the sites get, for the tests of this folder.
#include <zlib.h>

#include <algorithm>
#include <fstream>
#include <mutex>
#include <set>

#include "../contact.hpp"
#include "online/tests/world.hpp"

namespace ox::online::logbook {
// What is waiting for the sites, with the rules of src/settings/uploads.cpp. A contact that is sent without
// having been "sending" first would be one that can go twice.
struct PretendUploads {
    explicit PretendUploads(Loop& loop, const FastTime& time) : time(time), bus(loop), me(bus, "Logbook") {
        me.look("uploads", [this](const json& a, const Caller&) { return waiting(a); });
        me.change("upload_done", [this](const json& a, const Caller&) {
            json sending = json::array();
            for (const json& report : a.at("contacts"))
                if (told(a.at("site"), report)) sending.push_back(row(report.at("id")));
            return sending;
        });
        me.change("confirmed", [this](const json& a, const Caller&) {
            CHECK(a.at("contacts").size() <= 500);
            for (const json& c : a.at("contacts")) confirmed[a.at("site")].push_back(c);
            return json(a.at("contacts").size());
        });
        me.start();
    }

    // Waits for these sites. at: when it was made, UTC.
    int64_t add(const json& more, const std::vector<std::string>& sites, double at) {
        const time_t t = static_cast<time_t>(at);
        char day[16], clock[16];
        std::strftime(day, sizeof day, "%Y%m%d", std::gmtime(&t));
        std::strftime(clock, sizeof clock, "%H%M%S", std::gmtime(&t));
        json c{{"at", static_cast<int64_t>(at)},
               {"call", "K1ABC"},
               {"qso_date", day},
               {"time_on", clock},
               {"qso_date_off", day},
               {"time_off", clock},
               {"band", "20m"},
               {"freq", "14.074000"},
               {"mode", "FT8"},
               {"submode", ""},
               {"rst_sent", "-10"},
               {"rst_rcvd", "-14"},
               {"station_callsign", "N0CALL"},
               {"my_gridsquare", "IO91WM"},
               // The real one never gives these out. If it did, they would still not go any further.
               {"comment", "a private comment"},
               {"notes", "a private note"}};
        c.update(more);
        const int64_t id = static_cast<int64_t>(contacts.size()) + 1;
        contacts[id] = c;
        for (const std::string& site : sites) queue[site][id] = {"waiting", "", time.now()};
        return id;
    }
    void tell() { me.changed("uploads"); }

    json row(int64_t id) const {
        json r = contacts.at(id);
        r["id"] = id;
        return r;
    }
    json waiting(const json& which) {
        ++asked;
        const auto& its = queue[which.at("site")];
        const bool lost = which.value("state", "") == "unknown", now = which.value("now", false);
        json rows = json::array();
        for (const auto& [id, u] : its) {
            const bool is_lost = u.state == "unknown" || u.state == "sending";
            const bool right = lost ? is_lost : u.state == "waiting" || (now && u.state == "refused");
            if (!right || id <= which.value("after", int64_t{0}) || rows.size() == which.value("limit", 100u))
                continue;
            if (!lost && !now && !by_itself) continue;
            rows.push_back(row(id));
            rows.back().update(
                {{"state", u.state}, {"reason", u.reason}, {"told", static_cast<int64_t>(u.told)}});
        }
        return rows;
    }
    // true: it's on its way from now on.
    bool told(const std::string& site, const json& report) {
        const int64_t id = report.at("id");
        const std::string state = report.at("state");
        const auto it = queue[site].find(id);
        if (!CHECK(it != queue[site].end())) return false;
        const std::string before = it->second.state;
        if (state == "sending" && before != "waiting" && before != "refused") return false;
        if (state == "sent") CHECK(before == "sending" || before == "unknown");
        it->second = {state, report.value("reason", ""), time.now()};
        history[site][id] += state + " ";
        return state == "sending";
    }
    std::string state(const std::string& site, int64_t id) { return queue[site][id].state; }
    std::string reason(const std::string& site, int64_t id) { return queue[site][id].reason; }
    int count(const std::string& site, const std::string& state) {
        return static_cast<int>(std::count_if(queue[site].begin(), queue[site].end(),
                                              [&](const auto& u) { return u.second.state == state; }));
    }

    struct Upload {
        std::string state, reason;
        double told = 0;
    };
    const FastTime& time;
    Bus bus;
    Service me;
    bool by_itself = true;  // logbook.auto_sync
    int asked = 0;
    std::map<int64_t, json> contacts;
    std::map<std::string, std::map<int64_t, Upload>> queue;
    std::map<std::string, std::map<int64_t, std::string>> history;
    std::map<std::string, std::vector<json>> confirmed;
};

// ---- What a site finds in a question

inline std::string body_of(const Asked& a) {
    const size_t at = a.whole.find("\r\n\r\n");
    return at == std::string::npos ? "" : a.whole.substr(at + 4);
}
inline std::string decoded(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i)
        if (text[i] == '%' && i + 2 < text.size())
            out += static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16)), i += 2;
        else
            out += text[i] == '+' ? ' ' : text[i];
    return out;
}
// "a=1&b=2", also when it's behind the "?" of a path.
inline Fields form_in(const std::string& text) {
    Fields all;
    size_t at = text.find('?') == std::string::npos ? 0 : text.find('?') + 1;
    while (at < text.size()) {
        const size_t end = std::min(text.find('&', at), text.size()), is = text.find('=', at);
        if (is < end) all[decoded(text.substr(at, is - at))] = decoded(text.substr(is + 1, end - is - 1));
        at = end + 1;
    }
    return all;
}
// The file in a form as browsers send it.
inline std::string file_in(const std::string& body) {
    const std::string line = body.substr(0, body.find("\r\n"));
    const size_t name = body.find("filename=\""), from = body.find("\r\n\r\n", name);
    if (line.empty() || name == std::string::npos || from == std::string::npos) return "";
    return body.substr(from + 4, body.find("\r\n" + line, from + 4) - from - 4);
}
inline std::string unpacked(const std::string& gz) {
    std::string out(5'000'000, 0);
    z_stream z{};
    if (!CHECK(inflateInit2(&z, 15 + 16) == Z_OK)) return "";
    z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(gz.data()));
    z.avail_in = static_cast<uInt>(gz.size());
    z.next_out = reinterpret_cast<Bytef*>(out.data());
    z.avail_out = static_cast<uInt>(out.size());
    CHECK_EQ(inflate(&z, Z_FINISH), Z_STREAM_END);
    out.resize(z.total_out);
    inflateEnd(&z);
    return out;
}
inline std::vector<Fields> contacts_in(const std::string& adif) {
    std::vector<Fields> all;
    AdifFile file(adif);
    while (auto fields = file.next())
        if (fields->contains("call")) all.push_back(*fields);
    return all;
}

// ---- All four of them, as they should be

// Keeps what it got, like the real ones, and says how often each contact has arrived.
struct PretendSites {
    void arrives(const std::string& site, const std::string& call, std::string day, std::string time) {
        std::erase_if(day, [](char c) { return c == '-'; });
        std::erase_if(time, [](char c) { return c == ':' || c == 'Z'; });
        const std::lock_guard lock(mutex);
        ++arrived[site][call + " " + day + " " + time.substr(0, 4)];
    }
    bool has(const std::string& site, const std::string& contact) {
        const std::lock_guard lock(mutex);
        return arrived[site].contains(contact);
    }
    // How many contacts it has. Each more than once counts as a mistake.
    int have(const std::string& site) {
        const std::lock_guard lock(mutex);
        for (const auto& [contact, times] : arrived[site])
            check_equal(times, 1, (site + " " + contact).c_str(), __FILE__, __LINE__);
        return static_cast<int>(arrived[site].size());
    }

    Answered qrz(const Asked& a) {
        const Fields f = form_in(body_of(a));
        if (f.at("KEY") != "0000-KEY-1111")
            return {200, "STATUS=AUTH&RESULT=AUTH&REASON=invalid api key 0000-BAD-KEY"};
        if (f.at("ACTION") == "STATUS") return {200, "RESULT=OK&COUNT=1&DATA=BOOKID%3A1"};
        if (f.at("ACTION") == "FETCH" && f.at("OPTION").find("CALL:") != std::string::npos) {
            std::string found;
            const std::lock_guard lock(mutex);
            for (const auto& [contact, times] : arrived["qrz"])
                found += "&lt;call:5&gt;" + contact.substr(0, 5) + "&lt;band:3&gt;20m&lt;qso_date:8&gt;" +
                         contact.substr(6, 8) + "&lt;time_on:4&gt;" + contact.substr(15) + "&lt;eor&gt;\n";
            return {200, found.empty() ? "RESULT=FAIL&COUNT=0&REASON=no log entries found"
                                       : "RESULT=OK&COUNT=1&ADIF=" + found};
        }
        if (f.at("ACTION") == "FETCH") return {200, "RESULT=FAIL&COUNT=0&REASON=no log entries found"};
        const auto c = contacts_in(f.at("ADIF"));
        if (c.size() != 1) return {200, "RESULT=FAIL&REASON=bad ADIF"};
        arrives("qrz", c[0].at("call"), c[0].at("qso_date"), c[0].at("time_on"));
        return {200, "RESULT=OK&LOGID=1&COUNT=1"};
    }

    Answered eqsl(const Asked& a) {
        if (a.path.find("DownloadInBox") != std::string::npos)
            return {200, "<html>You have no log entries</html>"};
        const std::string body = body_of(a);
        if (body.find("\r\n\r\nhunter2 eqsl\r\n") == std::string::npos)
            return {200, "<html>Error: No match on eQSL_User/eQSL_Pswd</html>"};
        int n = 0;
        for (const Fields& c : contacts_in(file_in(body))) {
            arrives("eqsl", c.at("call"), c.at("qso_date"), c.at("time_on"));
            ++n;
        }
        const std::string all = std::to_string(n);
        return {200,
                "<HTML><BODY>\r\nResult: " + all + " out of " + all + " records added<BR>\r\n</BODY></HTML>"};
    }

    Answered lotw(const Asked& a) {
        if (a.path.starts_with("/lotw/lotwuser")) {
            const Fields f = form_in(a.path);
            if (f.at("password") != "hunter2 lotw") return {200, "<html>Username/password incorrect</html>"};
            std::string list =
                "ARRL Logbook of the World Status Report\n<PROGRAMID:4>LoTW\n<APP_LoTW_LASTQSL:19>2026-12-31 "
                "12:00:00\n<eoh>\n";
            const std::lock_guard lock(mutex);
            if (f.at("qso_qsl") == "no")
                for (const auto& [contact, times] : arrived["lotw"])
                    list += "<CALL:5>" + contact.substr(0, 5) + "\n<BAND:3>20M\n<QSO_DATE:8>" +
                            contact.substr(6, 8) + "\n<TIME_ON:6>" + contact.substr(15) + "00\n<eor>\n";
            return {200, list + "<APP_LoTW_EOF>\n"};
        }
        for (const std::string log = unpacked(file_in(body_of(a))); const Fields& c : contacts_in_tq8(log))
            arrives("lotw", c.at("call"), c.at("qso_date"), c.at("qso_time"));
        return {200,
                "<HTML><!-- .UPL. accepted -->\n<!-- .UPLMESSAGE. File queued for processing --></HTML>"};
    }
    static std::vector<Fields> contacts_in_tq8(const std::string& log) {
        auto all = contacts_in(log);
        std::erase_if(all, [](const Fields& f) { return !f.contains("qso_time"); });  // where they were made
        return all;
    }

    Answered clublog(const Asked& a) {
        if (a.whole.find("Authorization: Bearer token-of-mine\r\n") == std::string::npos)
            return {401, R"({"error":{"code":"unauthorized","message":"No such token"}})"};
        if (a.path.find("/me/usage") != std::string::npos) return {200, R"({"requests":3})"};
        if (a.path.find("/matches") != std::string::npos)
            return {200, R"({"matches":[],"next_cursor":null})"};
        const json question = json::parse(body_of(a));
        if (a.path.ends_with("/qsos/query")) {
            const std::string from = question.at("filters")[0].at("from");
            json found = json::array();
            const std::lock_guard lock(mutex);
            for (const auto& [contact, times] : arrived["clublog"])
                if (std::abs(std::stoi(contact.substr(15)) -
                             std::stoi(from.substr(11, 2) + from.substr(14, 2))) < 3)
                    found.push_back({{"qsoid", 7}});
            return {200, json{{"qsos", found}}.dump()};
        }
        json results = json::array();
        for (const json& c : question.at("qsos")) {
            const std::string at = c.at("datetime");
            arrives("clublog", c.at("dxcall"), at.substr(0, 10), at.substr(11));
            results.push_back({{"status", "created"}, {"qsoid", 7}});
        }
        return {200, json{{"results", results}}.dump()};
    }

    Answered answer(const std::string& site, const Asked& a) {
        return site == "qrz" ? qrz(a) : site == "eqsl" ? eqsl(a) : site == "lotw" ? lotw(a) : clublog(a);
    }

    std::mutex mutex;
    std::map<std::string, std::map<std::string, int>> arrived;
};

inline const std::vector<std::string> all_four{"lotw", "qrz", "eqsl", "clublog"};

inline std::string file(const std::string& name) {
    std::ifstream in(std::string(LOTW) + "/" + name, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
}  // namespace ox::online::logbook
