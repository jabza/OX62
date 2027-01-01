// QRZ's logbook, www.qrz.com/docs/logbook/QRZLogbookAPI.html. One contact in each request. A key belongs to
// one logbook there, which is for one callsign only: QRZ looks at that itself and refuses the others.
#include <algorithm>
#include <set>

#include "../hostile.hpp"
#include "site.hpp"

namespace ox::online::logbook {
namespace {
constexpr int page_size = 250;  // what QRZ advises
constexpr size_t most_collected = 200'000, most_pages = most_collected / page_size;

// RESULT=OK&LOGID=130877825&COUNT=1. What is behind ADIF= has "&" of its own, as the codes of "<" and ">".
struct Said {
    std::string result, reason, adif;
    int count = -1;
};
std::string from_url(const std::string& text) {
    const auto digit = [](char c) {
        return c >= '0' && c <= '9'   ? c - '0'
               : c >= 'a' && c <= 'f' ? c - 'a' + 10
               : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                      : -1;
    };
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        const int a = i + 2 < text.size() ? digit(text[i + 1]) : -1, b = a < 0 ? -1 : digit(text[i + 2]);
        if (text[i] == '%' && b >= 0) {
            out += static_cast<char>(a * 16 + b);
            i += 2;
        } else {
            out += text[i] == '+' ? ' ' : text[i];
        }
    }
    return out;
}
std::string with_signs(std::string_view text) {
    std::string out;
    while (!text.empty()) {
        size_t length = 1;
        char sign = text[0];
        for (const auto& [code, is] : {std::pair{"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}})
            if (text.starts_with(code)) length = std::string_view(code).size(), sign = is;
        out += sign;
        text.remove_prefix(length);
    }
    return out;
}

// Where the next name of theirs begins, or the end.
size_t next_name(std::string_view body, size_t from) {
    for (size_t at = body.find('&', from); at != std::string::npos; at = body.find('&', at + 1))
        for (const char* name : {"&RESULT=", "&COUNT=", "&LOGIDS=", "&REASON="})
            if (body.substr(at).starts_with(name)) return at;
    return body.size();
}

Said read(const std::string& body) {
    Said s;
    for (size_t at = 0; at < body.size();) {
        const size_t is = body.find('=', at);
        if (is == std::string::npos) break;
        const std::string name = clean(body.substr(at, std::min<size_t>(is - at, 20)), 20);
        if (name == "ADIF") {  // to the end, or to the next name of theirs
            const size_t end = next_name(body, is);
            s.adif = with_signs(std::string_view(body).substr(is + 1, end - is - 1));
            if (s.adif.find('<') == std::string::npos) s.adif = from_url(s.adif);
            at = end + 1;
            continue;
        }
        const size_t end = std::min(body.size(), body.find('&', is));
        const std::string value = from_url(body.substr(is + 1, end - is - 1));
        if (name == "RESULT") s.result = clean(value, 20);
        if (name == "REASON") s.reason = value;
        if (name == "COUNT" && value.size() < 9 && !value.empty() &&
            value.find_first_not_of("0123456789 \r\n") == std::string::npos)
            s.count = std::atoi(value.c_str());
        at = end + 1;
    }
    return s;
}
bool says(const std::string& reason, std::initializer_list<const char*> words) {
    std::string small = reason;
    std::transform(small.begin(), small.end(), small.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return std::any_of(words.begin(), words.end(),
                       [&](const char* w) { return small.find(w) != std::string::npos; });
}
bool is_none(const Said& s) {
    return s.count == 0 || says(s.reason, {"no log", "not found", "no record", "no match", "no result"});
}
// The key isn't one, or may not do this. The reason itself isn't shown, as it may have the key in it.
bool is_login(const Said& s) {
    return s.result == "AUTH" ||
           (s.result == "FAIL" && says(s.reason, {"api key", "access key", "invalid key", "subscription",
                                                  "privilege", "permission"}));
}
constexpr char refused_key[] = "QRZ refused the key. Is it the right one, and is your subscription paid?";
}  // namespace

class Qrz : public Site {
public:
    using Site::Site;
    const char* id() const override { return "qrz"; }
    const char* name() const override { return "QRZ"; }
    std::string missing_to_send() const override {
        return logins_.has("qrz.key") ? "" : "Add your API key from QRZ first.";
    }
    size_t at_once() const override { return 1; }
    void login_changed() override { not_this_key_.clear(); }

    std::string not_ours(const Contact& c) const override {
        return not_this_key_.contains(c["station_callsign"])
                   ? "QRZ's key isn't for " + c["station_callsign"] + "."
                   : "";
    }

    void send(const std::vector<Contact>& contacts, std::function<void(const Sent&)> fn) override {
        const Contact c = contacts.at(0);
        ask({{"ACTION", "INSERT"}, {"ADIF", adif_record(c)}}, [this, c, fn](const Reply& r, const Said& s) {
            if (r.how != How::ok) return fn({without_answer(r), no_answer, {}}), false;
            if (s.result == "FAIL" && says(s.reason, {"station_callsign", "station callsign"})) {
                not_this_key_.insert(c["station_callsign"]);
                return fn({Went::done, "", {{Result::waiting, not_ours(c)}}}), true;
            }
            if (is_login(s)) return fn({Went::refused, refused_key, {}}), true;
            if (s.result == "OK" || s.result == "REPLACE" ||
                (s.result == "FAIL" && says(s.reason, {"duplicate"})))
                return fn({Went::done, "", {{Result::sent}}}), true;
            if (s.result != "FAIL") return fn({Went::not_known, no_answer, {}}), false;
            const std::string why = logins_.hide(s.reason, 120);
            return fn({Went::done, "", {{Result::refused, why.empty() ? "QRZ doesn't say why." : why}}}),
                   true;
        });
    }

    void test(std::function<void(const Tested&)> fn) override {
        ask({{"ACTION", "STATUS"}}, [fn](const Reply& r, const Said& s) {
            if (r.how != How::ok || s.result.empty()) return fn({false, no_answer}), false;
            const bool ok = s.result == "OK";
            return fn({ok, ok ? "" : refused_key}), true;
        });
    }

    void fetch(const std::string& since, std::function<void(const Fetched&)> fn) override {
        collected_.clear();
        pages_ = 0;
        began_ = today();
        fetch_page(since, 0, std::move(fn));
    }

    void look_for(const Contact& c, std::function<void(There)> fn) override {
        const std::string day =
            c["qso_date"].substr(0, 4) + "-" + c["qso_date"].substr(4, 2) + "-" + c["qso_date"].substr(6);
        ask({{"ACTION", "FETCH"}, {"OPTION", "TYPE:ADIF,CALL:" + c["call"] + ",BETWEEN:" + day + "+" + day}},
            [c, fn](const Reply& r, const Said& s) {
                if (r.how != How::ok || s.result.empty()) return fn(There::no_answer), false;
                if (is_login(s)) return fn(There::no_login), true;
                if (s.result != "OK") return fn(is_none(s) ? There::no : There::not_known), true;
                AdifFile file(s.adif);
                There there = There::no;
                while (const auto fields = file.next()) {
                    const auto found = confirmed_from(*fields, {});
                    if (found && found->call == c["call"] && found->band == c["band"] &&
                        found->time == c["time_on"].substr(0, 4))
                        there = There::yes;
                }
                return fn(there), true;
            });
    }

private:
    static constexpr char no_answer[] = "QRZ doesn't answer as it should.";

    void ask(Fields fields, std::function<bool(const Reply&, const Said&)> fn) {
        fields["KEY"] = logins_.get("qrz.key");
        online_.fetcher().ask({.site = "qrz",
                               .path = "/api",
                               .body = form(fields),
                               .type = "application/x-www-form-urlencoded"},
                              [fn](const Reply& r) { return fn(r, read(r.body)); });
    }

    void fetch_page(const std::string& since, int64_t after, std::function<void(const Fetched&)> fn) {
        ask({{"ACTION", "FETCH"},
             {"OPTION", "TYPE:ADIF,STATUS:CONFIRMED," + (since.empty() ? "" : "MODSINCE:" + since + ",") +
                            "MAX:" + std::to_string(page_size) + ",AFTERLOGID:" + std::to_string(after)}},
            [this, since, after, fn](const Reply& r, const Said& s) {
                if (r.how != How::ok || s.result.empty())
                    return fn({without_answer(r), no_answer, {}, ""}), false;
                if (is_login(s)) return fn({Went::refused, refused_key, {}, ""}), true;
                if (s.result != "OK" && !is_none(s)) return fn({Went::nothing, no_answer, {}, ""}), true;
                const auto [contacts, last] = take(s.adif);
                // Only ever forward, and not for ever, whatever QRZ answers.
                if (contacts >= page_size && last >= after && ++pages_ < most_pages) {
                    fetch_page(since, last + 1, fn);
                    return true;
                }
                const auto all = std::make_shared<std::vector<Confirmed>>(std::move(collected_));
                fn({Went::done, "",
                    [all, i = size_t{0}]() mutable -> std::optional<Confirmed> {
                        if (i >= all->size()) return {};
                        return (*all)[i++];
                    },
                    began_});
                return true;
            });
    }

    // Keeps what is confirmed. How many there were, and the last one's number at QRZ.
    std::pair<int, int64_t> take(const std::string& adif) {
        AdifFile file(adif);
        int contacts = 0;
        int64_t last = 0;
        while (const auto fields = file.next()) {
            ++contacts;
            const auto number = fields->find("app_qrzlog_logid");
            if (number != fields->end() && number->second.size() < 18)
                last = std::max<int64_t>(last, std::atoll(number->second.c_str()));
            const auto status = fields->find("app_qrzlog_status");
            const bool confirmed = status == fields->end() || status->second == "C";
            if (auto c =
                    confirmed_from(*fields, {"app_qrzlog_qsldate", "qrzcom_qso_download_date", "qslrdate"});
                c && confirmed)
                collected_.push_back(std::move(*c));
        }
        return {last ? contacts : 0, last};  // without a number there's no way to the next page
    }

    std::string today() const {
        const time_t now = static_cast<time_t>(online_.clock().now());
        char day[16];
        std::strftime(day, sizeof day, "%Y-%m-%d", std::gmtime(&now));
        return day;
    }

    std::set<std::string> not_this_key_;  // callsigns whose contacts QRZ turned away
    std::vector<Confirmed> collected_;    // from the pages so far
    size_t pages_ = 0;
    std::string began_;  // the day of the first page
};

std::unique_ptr<Site> qrz_site(Online& online, const Logins& logins) {
    return std::make_unique<Qrz>(online, logins);
}
}  // namespace ox::online::logbook
