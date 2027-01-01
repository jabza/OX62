// Club Log, clublog.org/support/knowledgebase/rest-api. Its rules are strict, and it locks out a program that
// doesn't keep them: nothing is asked again after a "no", and every question names the person's callsign.
#include <algorithm>
#include <set>

#include "../hostile.hpp"
#include "site.hpp"

namespace ox::online::logbook {
namespace {
constexpr char no_answer[] = "Club Log doesn't answer as it should.";
constexpr char refused_token[] = "Club Log refused the token.";
constexpr char test_token[] = "That's a token for trying out: Club Log keeps nothing that is sent with it.";
constexpr size_t most_collected = 200'000, most_pages = 400;

// "20261231" and "201530" as "2026-12-31T20:15:30Z".
std::string iso(const std::string& day, std::string time) {
    if (day.size() != 8 || time.size() < 4) return "";
    time.resize(6, '0');
    return day.substr(0, 4) + "-" + day.substr(4, 2) + "-" + day.substr(6) + "T" + time.substr(0, 2) + ":" +
           time.substr(2, 2) + ":" + time.substr(4) + "Z";
}

// Its pages for programmers say what is in a list, but not always what it's called there.
std::string first_of(const json& row, std::initializer_list<const char*> names) {
    for (const char* name : names)
        if (const std::string text = text_of(row, name, 40); !text.empty()) return text;
    return "";
}
const json& list_in(const json& answer) {
    for (const char* name : {"matches", "qsos", "rows", "results"})
        if (const json& list = list_of(answer, name); !list.empty()) return list;
    return list_of(answer, "matches");
}

std::optional<Confirmed> match(const json& row) {
    const std::string time = first_of(row, {"datetime", "time", "date"}), mode = text_of(row, "mode", 20);
    std::string band = text_of(row, "band", 8);
    if (const auto number = number_of(row, "band"); band.empty() && number && *number > 0 && *number < 3000)
        band = std::to_string(static_cast<int>(*number));
    if (!band.empty() && band.find_first_not_of("0123456789") == std::string::npos)
        band += band == "70" || band == "23" || band == "13" ? "cm" : "m";
    std::string clock = time.size() >= 16 ? time.substr(11, 2) + time.substr(14, 2) : "";
    return confirmed_from({{"call", first_of(row, {"dxcall", "callsign", "call", "other"})},
                           {"band", band},
                           {"mode", mode.find_first_not_of("0123456789") == std::string::npos ? "" : mode},
                           {"qso_date", time.substr(0, 10)},
                           {"time_on", clock}},
                          {});
}

bool has_contact(const json& j) {
    if (number_of(j, "qsoid") || !text_of(j, "qsoid", 20).empty()) return true;
    return j.is_structured() && std::any_of(j.begin(), j.end(), has_contact);
}
}  // namespace

class ClubLog : public Site {
public:
    using Site::Site;
    const char* id() const override { return "clublog"; }
    const char* name() const override { return "Club Log"; }
    std::string missing_to_send() const override {
        if (!logins_.has("clublog.token")) return "Add your token from Club Log first.";
        return my_call().empty() ? "Type your callsign first, in Settings." : "";
    }

    size_t at_once() const override { return 100; }
    // A "no" for one callsign is for the whole request.
    std::string group(const Contact& c) const override {
        return its_call(c) + (alone_.contains(c.id) ? " " + std::to_string(c.id) : "");
    }
    std::string not_ours(const Contact& c) const override {
        return not_this_account_.contains(its_call(c))
                   ? "Your account at Club Log isn't for " + its_call(c) + "."
                   : "";
    }
    void login_changed() override {
        not_this_account_.clear();
        alone_.clear();
    }

    void send(const std::vector<Contact>& contacts, std::function<void(const Sent&)> fn) override {
        json all = json::array();
        for (const Contact& c : contacts) all.push_back(to_club_log(c));
        ask("/qso/batch", {{"qsos", all}}, [this, contacts, fn](const Reply& r, const json& answer) {
            if (r.status == 401) return fn({Went::refused, refused_token, {}}), true;
            if (r.status == 403) {
                not_this_account_.insert(its_call(contacts[0]));
                return fn({Went::done, "", {contacts.size(), {Result::waiting, not_ours(contacts[0])}}}),
                       true;
            }
            if (r.status == 422) return fn({Went::done, "", none_taken(contacts, answer)}), true;
            if (r.how != How::ok) return fn({without_answer(r), no_answer, {}}), false;
            const json& said = list_of(answer, "results");
            if (said.size() != contacts.size()) return fn({Went::not_known, no_answer, {}}), false;
            if (is_true(said[0], "test_mode") || is_true(answer, "test_mode"))
                return fn({Went::refused, test_token, {}}), true;
            std::vector<Result> results;
            for (const json& one : said) results.push_back(result(one));
            return fn({Went::done, "", std::move(results)}), true;
        });
    }

    void test(std::function<void(const Tested&)> fn) override {
        ask("/me/usage?days=1", nullptr, [fn](const Reply& r, const json& answer) {
            if (r.status == 401) return fn({false, refused_token}), true;
            const bool ok = r.how == How::ok && answer.is_object();
            return fn({ok, ok ? "" : no_answer}), ok;
        });
    }

    void fetch(const std::string& since, std::function<void(const Fetched&)> fn) override {
        const time_t now = static_cast<time_t>(online_.clock().now());
        char day[16];
        std::strftime(day, sizeof day, "%Y-%m-%d", std::gmtime(&now));
        began_ = day;
        collected_.clear();
        pages_ = 0;
        std::vector<std::string> calls{my_call()};
        if (const std::string ending = online_.settings().get("me.ending", std::string()); !ending.empty())
            calls.push_back(my_call() + ending);
        fetch_page(calls, since, "", std::move(fn));
    }

    void look_for(const Contact& c, std::function<void(There)> fn) override {
        const auto at = [&](int64_t s) {
            const time_t t = static_cast<time_t>(s);
            char text[32];
            std::strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&t));
            return std::string(text);
        };
        const json filter{
            {"dxcall", c["call"]}, {"band", c["band"]}, {"from", at(c.at - 60)}, {"to", at(c.at + 60)}};
        ask("/logs/" + its_call(c) + "/qsos/query", {{"filters", {filter}}},
            [fn](const Reply& r, const json& answer) {
                if (r.status == 401) return fn(There::no_login), true;
                if (r.status == 403 || r.status == 404 || r.status == 422) return fn(There::not_known), true;
                if (r.how != How::ok || !answer.is_object()) return fn(There::no_answer), false;
                const bool wrong =
                    answer.dump(-1, ' ', false, json::error_handler_t::ignore).find("\"error\"") !=
                    std::string::npos;
                return fn(has_contact(answer) ? There::yes : wrong ? There::not_known : There::no), true;
            });
    }

private:
    std::string my_call() const { return online_.settings().get("me.call", std::string()); }
    std::string its_call(const Contact& c) const {
        if (!c["station_callsign"].empty()) return c["station_callsign"];
        return my_call() + online_.settings().get("me.ending", std::string());
    }

    json to_club_log(const Contact& c) const {
        json j{{"call", its_call(c)},
               {"dxcall", c["call"]},
               {"datetime", iso(c["qso_date"], c["time_on"])},
               {"band", c["band"]},
               {"mode", c["mode"]}};
        for (const auto& [field, name] : {std::pair{"submode", "submode"},
                                          {"freq", "freq"},
                                          {"rst_sent", "rst_sent"},
                                          {"rst_rcvd", "rst_rcvd"},
                                          {"gridsquare", "grid"},
                                          {"prop_mode", "prop_mode"},
                                          {"sat_name", "sat_name"}})
            if (!c[field].empty()) j[name] = c[field];
        return j;
    }

    Result result(const json& one) const {
        const std::string status = text_of(one, "status", 20), message = text_of(one, "message", 2000);
        const bool dropped = message.find("dropped") != std::string::npos;
        if (!dropped && (status == "created" || status == "duplicate" || status == "updated"))
            return {Result::sent};
        const std::string why = logins_.hide(message.empty() ? text_of(one, "error", 2000) : message, 120);
        return {Result::refused, why.empty() ? "Club Log doesn't say why." : why};
    }

    // 422: nothing was written. What was wrong with one of many shows when they go one by one.
    std::vector<Result> none_taken(const std::vector<Contact>& contacts, const json& answer) {
        if (contacts.size() > 1) {
            for (const Contact& c : contacts) alone_.insert(c.id);
            return {contacts.size(), {Result::again}};
        }
        const json error = answer.is_object() && answer.contains("error") ? answer["error"] : json();
        const std::string why = logins_.hide(text_of(error, "message", 2000), 120);
        return {{Result::refused, why.empty() ? "Club Log doesn't say why." : why}};
    }

    // body null: nothing is sent with it.
    void ask(const std::string& path, const json& body, std::function<bool(const Reply&, const json&)> fn) {
        Question q{.site = "clublog", .path = "/api/v1" + path};
        q.headers = {"Authorization: Bearer " + logins_.get("clublog.token"),
                     // "The User-Agent must contain the user's own callsign."
                     "User-Agent: OX62/" OX62_VERSION " (" + my_call() + ")"};
        if (!body.is_null()) {
            q.type = "application/json";
            q.body = body.dump(-1, ' ', false, json::error_handler_t::replace);
        }
        online_.fetcher().ask(std::move(q),
                              [fn](const Reply& r) { return fn(r, read_json(r.body).value_or(nullptr)); });
    }

    // One page after the other, for one callsign after the other.
    void fetch_page(std::vector<std::string> calls, const std::string& since, const std::string& cursor,
                    std::function<void(const Fetched&)> fn) {
        if (calls.empty() || collected_.size() > most_collected || ++pages_ > most_pages) {
            const auto all = std::make_shared<std::vector<Confirmed>>(std::move(collected_));
            return fn({Went::done, "",
                       [all, i = size_t{0}]() mutable -> std::optional<Confirmed> {
                           if (i >= all->size()) return {};
                           return (*all)[i++];
                       },
                       began_});
        }
        const std::string path = "/logs/" + calls[0] + "/matches?limit=1000" +
                                 (since.empty() ? "" : "&since=" + since) +
                                 (cursor.empty() ? "" : "&cursor=" + url_encoded(cursor));
        ask(path, nullptr, [this, calls, since, cursor, fn](const Reply& r, const json& answer) {
            if (r.status == 401) return fn({Went::refused, refused_token, {}, ""}), true;
            const std::vector<std::string> others(calls.begin() + 1, calls.end());
            // No log under this callsign.
            if (r.status == 403 || r.status == 404) return fetch_page(others, since, "", fn), true;
            if (r.how != How::ok || !answer.is_object()) return fn({Went::nothing, no_answer, {}, ""}), false;
            for (const json& row : list_in(answer))
                if (auto c = match(row)) collected_.push_back(std::move(*c));
            const std::string next = text_of(answer, "next_cursor", 500);
            const bool more = !next.empty() && next != cursor;
            return fetch_page(more ? calls : others, since, more ? next : "", fn), true;
        });
    }

    std::set<std::string> not_this_account_;  // callsigns whose contacts Club Log turned away
    std::set<int64_t> alone_;                 // contacts that go one by one
    std::vector<Confirmed> collected_;
    size_t pages_ = 0;  // two that name each other as the next one would never end
    std::string began_;
};

std::unique_ptr<Site> clublog_site(Online& online, const Logins& logins) {
    return std::make_unique<ClubLog>(online, logins);
}
}  // namespace ox::online::logbook
