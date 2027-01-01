// eQSL. Sending: www.eqsl.cc/qslcard/ImportADIF.txt. Cards that came: www.eqsl.cc/qslcard/DownloadInBox.txt.
// It answers with pages for people, in which a few words are agreed upon. They are all that is read.
#include <algorithm>
#include <set>

#include "../hostile.hpp"
#include "site.hpp"

namespace ox::online::logbook {
namespace {
constexpr char no_answer[] = "eQSL doesn't answer as it should.";
constexpr char refused_login[] = "eQSL refused the username or the password.";
constexpr char refused_place[] = "eQSL has more than one place for you. Type the name of the right one.";

std::string capitals(std::string text) {
    for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return text;
}
std::string small(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}
bool has(const std::string& text, const char* words) {
    return text.find(words) != std::string::npos;
}

// What is wrong with the login, or empty. words: the page in small letters.
std::string login_trouble(const std::string& words) {
    if (has(words, "no match on eqsl_user") || has(words, "no such username")) return refused_login;
    if (has(words, "error") && (has(words, "multiple accounts") || has(words, "nickname")))
        return refused_place;
    return "";
}

// "Result: 3 out of 5 records added". false when it isn't there.
bool result_of(const std::string& words, int& added, int& of) {
    const size_t at = words.find("result: ");
    return at != std::string::npos &&
           std::sscanf(words.c_str() + at, "result: %6d out of %6d record", &added, &of) == 2;
}

// "Warning: Y=2026 M=12 D=31 Bad record: Duplicate". It says the day of the contact that wasn't added, but
// not for certain which one of that day it was.
struct Warning {
    std::string day;  // "20261231"
    std::string what;
};
std::vector<Warning> warnings(const std::string& words) {
    std::vector<Warning> all;
    for (size_t at = words.find("warning: y="); at != std::string::npos;) {
        const size_t next = words.find("warning: y=", at + 1);
        const size_t end = std::min({next, words.find("result: ", at), words.size()});
        const std::string one = words.substr(at, end - at);
        int y = 0, m = 0, d = 0, read = 0;
        if (std::sscanf(one.c_str(), "warning: y=%4d m=%2d d=%2d %n", &y, &m, &d, &read) == 3 && read > 0) {
            char day[40];
            std::snprintf(day, sizeof day, "%04d%02d%02d", y, m, d);
            all.push_back({day, one.substr(static_cast<size_t>(read))});
        }
        at = next;
    }
    return all;
}
}  // namespace

class Eqsl : public Site {
public:
    using Site::Site;
    const char* id() const override { return "eqsl"; }
    const char* name() const override { return "eQSL"; }
    std::string missing_to_send() const override {
        if (!logins_.has("eqsl.user")) return "Add your username from eQSL first.";
        return logins_.has("eqsl.password") ? "" : "Add your password from eQSL first.";
    }

    size_t at_once() const override { return 100; }
    std::string group(const Contact& c) const override {
        return alone_.contains(c.id) ? std::to_string(c.id) : "";
    }
    void login_changed() override { alone_.clear(); }

    // The username is the callsign, and eQSL puts everything under it, whatever the contact says.
    std::string not_ours(const Contact& c) const override {
        const std::string mine = capitals(logins_.get("eqsl.user")), its = capitals(c["station_callsign"]);
        return its.empty() || its == mine ? "" : "Your login at eQSL isn't for " + its + ".";
    }

    void send(const std::vector<Contact>& contacts, std::function<void(const Sent&)> fn) override {
        std::string records;
        for (const Contact& c : contacts) records += record(adif_record(c));
        ask(records, [this, contacts, fn](const Reply& r, const std::string& words) {
            if (r.how != How::ok) return fn({without_answer(r), no_answer, {}}), false;
            if (const std::string why = login_trouble(words); !why.empty())
                return fn({Went::refused, why, {}}), true;
            if (has(words, "system is down")) return fn({Went::nothing, no_answer, {}}), false;
            int added = 0, of = 0;
            if (!result_of(words, added, of)) return fn({Went::not_known, no_answer, {}}), false;
            std::vector<Result> results =
                results_for(contacts, static_cast<size_t>(std::max(added, 0)), warnings(words));
            if (results.empty()) return fn({Went::not_known, no_answer, {}}), false;
            return fn({Went::done, "", std::move(results)}), true;
        });
    }

    // A contact without a callsign, which eQSL turns away after it has looked at the login.
    void test(std::function<void(const Tested&)> fn) override {
        const time_t now = static_cast<time_t>(online_.clock().now());
        char when[60];
        std::strftime(when, sizeof when, "<QSO_DATE:8>%Y%m%d <TIME_ON:4>%H%M ", std::gmtime(&now));
        ask(record(when + std::string("<BAND:3>20M <MODE:2>CW <EOR>\n")),
            [fn](const Reply& r, const std::string& words) {
                const std::string trouble = login_trouble(words);
                int added = 0, of = 0;
                const bool looked = has(words, "bad callsign") || result_of(words, added, of);
                if (r.how != How::ok || (trouble.empty() && !looked)) return fn({false, no_answer}), false;
                return fn({trouble.empty(), trouble}), true;
            });
    }

    void fetch(const std::string& since, std::function<void(const Fetched&)> fn) override {
        // The time is read before, so that nothing that comes meanwhile is missed.
        const time_t now = static_cast<time_t>(online_.clock().now());
        char began[20];
        std::strftime(began, sizeof began, "%Y%m%d%H%M", std::gmtime(&now));
        Fields f{{"UserName", logins_.get("eqsl.user")}, {"Password", logins_.get("eqsl.password")}};
        if (logins_.has("eqsl.place")) f["QTHNickname"] = logins_.get("eqsl.place");
        if (!since.empty()) f["RcvdSince"] = since;
        online_.fetcher().ask(
            {.site = "eqsl", .path = "/qslcard/DownloadInBox.cfm?" + form(f), .has_password = true},
            [this, began = std::string(began), fn](const Reply& r) {
                if (r.how != How::ok) return fn({Went::nothing, no_answer, {}, ""}), false;
                const std::string words = small(words_of(r.body));
                if (const std::string why = login_trouble(words); !why.empty())
                    return fn({Went::refused, why, {}, ""}), true;
                if (has(words, "you have no log entries"))
                    return fn({Went::done, "", [] { return std::optional<Confirmed>(); }, began}), true;
                const std::string file = link_in(r.body);
                if (file.empty()) return fn({Went::nothing, no_answer, {}, ""}), false;
                fetch_file(file, began, fn);
                return true;
            });
    }

private:
    // The place is a field of the contact itself.
    std::string record(const std::string& contact) const {
        return adif_field("APP_EQSL_QTH_NICKNAME", logins_.get("eqsl.place")) + contact;
    }

    // What became of each, or nothing when that can't be told. Where several are from the day of a warning,
    // they go again one by one: eQSL keeps none of them twice, and says "Duplicate" to what it has.
    std::vector<Result> results_for(const std::vector<Contact>& contacts, size_t added,
                                    const std::vector<Warning>& said) {
        std::vector<Result> results(contacts.size());
        std::map<std::string, std::vector<std::string>> bad;  // by day
        size_t duplicates = 0;
        for (const Warning& w : said)
            if (has(w.what, "duplicate"))
                ++duplicates;
            else
                bad[w.day].push_back(logins_.hide(w.what, 100));
        const bool complete = added + said.size() == contacts.size();
        if (contacts.size() == 1) {
            if (added + duplicates > 0) return results;
            if (bad.empty()) return {};
            return {{Result::refused, bad.begin()->second[0]}};
        }
        for (size_t i = 0; i < contacts.size(); ++i) {
            const std::string& day = contacts[i]["qso_date"];
            const auto it = bad.find(day);
            if (complete && it == bad.end()) continue;
            const auto of_this_day = std::count_if(contacts.begin(), contacts.end(),
                                                   [&](const Contact& c) { return c["qso_date"] == day; });
            if (complete && of_this_day == static_cast<long>(it->second.size())) {
                results[i] = {Result::refused, it->second[0]};
            } else {
                results[i] = {Result::again};
                alone_.insert(contacts[i].id);
            }
        }
        return results;
    }

    void ask(const std::string& records, std::function<bool(const Reply&, const std::string& words)> fn) {
        Fields login{{"EQSL_USER", logins_.get("eqsl.user")}, {"EQSL_PSWD", logins_.get("eqsl.password")}};
        const std::string file = "Contacts from OX62\n" + adif_field("ADIF_VER", "3.1.8") +
                                 adif_field("PROGRAMID", "OX62") + "<EOH>\n" + records;
        Upload u = upload(login, "Filename", "ox62.adi", file);
        online_.fetcher().ask({.site = "eqsl",
                               .path = "/qslcard/ImportADIF.cfm",
                               .body = std::move(u.body),
                               .type = std::move(u.type)},
                              [fn](const Reply& r) { return fn(r, small(words_of(r.body))); });
    }

    // The way to the file with the cards: a link to an .adi on a page that says there is one. Only on eQSL
    // itself, whatever the page says.
    static std::string link_in(const std::string& page) {
        const std::string low = small(page);
        const size_t from = low.find("your adif log file has been built");
        if (from == std::string::npos) return "";
        for (size_t at = low.find("href=", from); at != std::string::npos; at = low.find("href=", at)) {
            at += low.compare(at + 5, 1, "\"") == 0 || low.compare(at + 5, 1, "'") == 0 ? 6 : 5;
            const size_t end = low.find_first_of("\"' >", at);
            if (end == std::string::npos || end - at > 300) return "";
            std::string link = page.substr(at, end - at);
            if (!small(link).ends_with(".adi")) continue;
            if (link.starts_with(".."))
                link = link.substr(2);  // the page is in /qslcard
            else if (!link.starts_with("/"))
                link = "/qslcard/" + link;
            const bool plain = link.find_first_not_of(
                                   "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
                                   "/._-") == std::string::npos;
            return plain && !has(link, "..") && !link.starts_with("//") ? link : "";
        }
        return "";
    }

    void fetch_file(const std::string& path, const std::string& began,
                    std::function<void(const Fetched&)> fn) {
        online_.fetcher().ask({.site = "eqsl", .path = path, .has_password = true},
                              [began, fn](const Reply& r) {
                                  const auto file = std::make_shared<AdifFile>(r.body);
                                  if (r.how != How::ok || !file->has_top())
                                      return fn({Went::nothing, no_answer, {}, ""}), false;
                                  const auto next = [file]() -> std::optional<Confirmed> {
                                      while (const auto fields = file->next()) {
                                          const auto listener = fields->find("app_eqsl_swl");
                                          if (listener != fields->end() && listener->second == "Y")
                                              continue;  // wasn't in contact
                                          if (auto c = confirmed_from(*fields, {"eqsl_qslrdate", "qslrdate"}))
                                              return c;
                                      }
                                      return {};
                                  };
                                  fn({Went::done, "", next, began});
                                  return true;
                              });
    }

    std::set<int64_t> alone_;  // contacts that go one by one
};

std::unique_ptr<Site> eqsl_site(Online& online, const Logins& logins) {
    return std::make_unique<Eqsl>(online, logins);
}
}  // namespace ox::online::logbook
