// Logbook of the World, lotw.arrl.org/lotw-help/developer-information. Contacts go there in a file that is
// signed with the person's certificate. Confirmations come with the login of LoTW's web page, which isn't
// needed for anything else.
#include <algorithm>

#include "../../hostile.hpp"
#include "../site.hpp"
#include "log.hpp"

namespace ox::online::logbook {
namespace {
constexpr char no_answer[] = "LoTW doesn't answer as it should.";
constexpr char refused_login[] = "LoTW refused the username or the password.";

// A list that was cut off says so by what is missing at its end. That sign may go away one day, and then it's
// the number at its top that has to be right.
bool is_whole(const std::string& list, const AdifFile& file) {
    if (list.find("<APP_LoTW_EOF>") != std::string::npos) return true;
    size_t n = 0;
    for (size_t at = list.find("<eor>"); at != std::string::npos; at = list.find("<eor>", at + 5)) ++n;
    const auto said = file.top().find("app_lotw_numrec");
    return said != file.top().end() && said->second == std::to_string(n);
}

// What is in a comment of LoTW's page: "<!-- .UPL. accepted -->".
std::string comment(const std::string& page, const std::string& name) {
    const size_t at = page.find("<!-- ." + name + ".");
    if (at == std::string::npos) return "";
    const size_t from = at + name.size() + 7, end = page.find("-->", from);
    return end == std::string::npos ? "" : clean(page.substr(from, std::min<size_t>(end - from, 5000)), 2000);
}

std::string day_words(const std::string& day) {  // "20260601" as "1 June 2026"
    const char* months[] = {"January", "February", "March",     "April",   "May",      "June",
                            "July",    "August",   "September", "October", "November", "December"};
    const int month = std::atoi(day.substr(4, 2).c_str());
    return std::to_string(std::atoi(day.substr(6).c_str())) + " " + months[std::clamp(month, 1, 12) - 1] +
           " " + day.substr(0, 4);
}
std::string day_of(double utc) {
    const time_t t = static_cast<time_t>(utc);
    char day[16];
    std::strftime(day, sizeof day, "%Y%m%d", std::gmtime(&t));
    return day;
}
}  // namespace

class Lotw : public Site {
public:
    using Site::Site;
    const char* id() const override { return "lotw"; }
    const char* name() const override { return "LoTW"; }

    std::string missing_to_send() const override {
        if (!certificate_) return "Add your certificate on the web page first.";
        if (certificate_->ends() < online_.clock().now())
            return "Your certificate ended on " + day_words(day_of(certificate_->ends())) +
                   ". Ask LoTW for a new one.";
        return "";
    }
    std::string missing_to_fetch() const override {
        return logins_.has("lotw.user") && logins_.has("lotw.password")
                   ? ""
                   : "Add your username and password from LoTW to get confirmations.";
    }
    // The certificate is for sending, the login for the rest.
    bool one_login() const override { return false; }
    void login_changed() override { certificate_ = Certificate::from_kept(logins_.get("lotw.certificate")); }

    size_t at_once() const override { return 500; }
    std::string group(const Contact& c) const override { return grid_of(c); }
    std::string not_ours(const Contact& c) const override {
        if (!certificate_) return "";
        const std::string its = c["station_callsign"], day = c["qso_date"];
        if (!its.empty() && its != certificate_->call()) return "LoTW's certificate isn't for " + its + ".";
        if (day < certificate_->from())
            return "LoTW's certificate is for contacts from " + day_words(certificate_->from()) + ".";
        if (day > certificate_->until())
            return "LoTW's certificate is for contacts until " + day_words(certificate_->until()) + ".";
        return "";
    }

    void send(const std::vector<Contact>& contacts, std::function<void(const Sent&)> fn) override {
        const Station station{.grid = grid_of(contacts.at(0))};
        std::string log;
        std::vector<Result> results;
        for (const Contact& c : contacts) {
            const Signed s = lotw_contact(*certificate_, station, c);
            log += s.text;
            results.push_back(s.why_not.empty() ? Result{} : Result{Result::refused, s.why_not});
        }
        if (log.empty()) return fn({Went::done, "", results});
        Upload u = upload({}, "upfile", "ox62.tq8",
                          tq8(lotw_top(*certificate_, station, "OX62/" OX62_VERSION) + log));
        online_.fetcher().ask(
            {.site = "lotw", .path = "/lotw/upload", .body = std::move(u.body), .type = std::move(u.type)},
            [this, results, fn](const Reply& r) {
                if (r.how != How::ok) return fn({without_answer(r), no_answer, {}}), false;
                const std::string said = comment(r.body, "UPL");
                if (said == "accepted") return fn({Went::done, "", results}), true;
                if (said != "rejected") return fn({Went::not_known, no_answer, {}}), false;
                // It's the whole file, so the certificate or the way it's written, and no single contact.
                const std::string why = logins_.hide(comment(r.body, "UPLMESSAGE"), 150);
                return fn({Went::refused, "LoTW didn't take it" + (why.empty() ? "." : ": " + why), {}}),
                       true;
            });
    }

    // Nothing can be sent for trying only. What can be is the login, and the certificate says its own.
    void test(std::function<void(const Tested&)> fn) override {
        if (const std::string missing = missing_to_send(); !missing.empty()) return fn({false, missing});
        const std::string good =
            "The certificate is good until " + day_words(day_of(certificate_->ends())) + ".";
        if (!missing_to_fetch().empty()) return fn({true, good});
        report({{"qso_qsl", "yes"}, {"qso_qslsince", iso_day(online_.clock().now())}},
               [fn, good](const Reply& r, AdifFile& file) {
                   if (r.how != How::ok) return fn({false, no_answer}), false;
                   return fn({file.has_top(), file.has_top() ? good : refused_login}), true;
               });
    }

    void fetch(const std::string& since, std::function<void(const Fetched&)> fn) override {
        // Without a day LoTW gives only what is new since the last time anybody asked with this login.
        report({{"qso_qsl", "yes"},
                {"qso_qslsince", since.empty() ? "1945-11-15" : since},
                {"qso_qsldetail", "no"}},
               [this, fn, since](const Reply& r, AdifFile& file) {
                   if (r.how != How::ok) return fn({Went::nothing, no_answer, {}, ""}), false;
                   if (!file.has_top()) return fn({Went::refused, refused_login, {}, ""}), true;
                   if (!is_whole(r.body, file)) return fn({Went::nothing, no_answer, {}, ""}), false;
                   const auto last = file.top().find("app_lotw_lastqsl");
                   const std::string day = last == file.top().end() ? "" : adif_day(last->second);
                   // From a day that hasn't come nothing would ever be new again.
                   const bool right = !day.empty() && day <= day_of(online_.clock().now() + 86400) &&
                                      last->second.find_first_not_of("0123456789-: ") == std::string::npos;
                   const std::string next_since = right ? last->second : since;
                   const auto all = std::make_shared<AdifFile>(std::move(file));
                   const auto next = [all]() -> std::optional<Confirmed> {
                       while (const auto fields = all->next()) {
                           const auto is = fields->find("qsl_rcvd");
                           if (is == fields->end() || is->second != "Y") continue;
                           if (auto c = confirmed_from(*fields, {"qslrdate"})) return c;
                       }
                       return {};
                   };
                   return fn({Went::done, "", next, next_since}), true;
               });
    }

    void look_for(const Contact& c, std::function<void(There)> fn) override {
        if (!missing_to_fetch().empty()) return fn(There::not_known);
        const std::string day = iso_day(static_cast<double>(c.at));
        report({{"qso_qsl", "no"},
                {"qso_qsorxsince", "1945-11-15"},
                {"qso_callsign", c["call"]},
                {"qso_startdate", day},
                {"qso_enddate", day}},
               [this, c, fn](const Reply& r, AdifFile& file) {
                   if (r.how != How::ok) return fn(There::no_answer), false;
                   if (!file.has_top()) return fn(There::no_login), true;
                   while (const auto fields = file.next()) {
                       const auto found = confirmed_from(*fields, {});
                       if (found && found->call == c["call"] && found->band == c["band"] &&
                           found->time == c["time_on"].substr(0, 4))
                           return fn(There::yes), true;
                   }
                   // LoTW can take a day until a contact that arrived is in its list.
                   const bool long_ago = static_cast<double>(c.told) + 86400 < online_.clock().now();
                   return fn(long_ago ? There::no : There::not_known), true;
               });
    }

private:
    static std::string grid_of(const Contact& c) { return c["my_gridsquare"].substr(0, 6); }
    static std::string iso_day(double utc) {
        const std::string day = day_of(utc);
        return day.substr(0, 4) + "-" + day.substr(4, 2) + "-" + day.substr(6);
    }

    // The password is in the address, as LoTW wants it. The Fetcher never writes an address down.
    void report(Fields which, std::function<bool(const Reply&, AdifFile&)> fn) {
        which.insert({{"login", logins_.get("lotw.user")},
                      {"password", logins_.get("lotw.password")},
                      {"qso_query", "1"}});
        online_.fetcher().ask(
            {.site = "lotw", .path = "/lotwuser/lotwreport.adi?" + form(which), .has_password = true},
            [fn](const Reply& r) {
                AdifFile file(r.how == How::ok ? r.body : "");
                return fn(r, file);
            });
    }

    std::optional<Certificate> certificate_;
};

std::unique_ptr<Site> lotw_site(Online& online, const Logins& logins) {
    return std::make_unique<Lotw>(online, logins);
}
}  // namespace ox::online::logbook
