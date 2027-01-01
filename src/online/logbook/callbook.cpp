#include "callbook.hpp"

#include <algorithm>

#include "../hostile.hpp"
#include "common/log.hpp"
#include "contact.hpp"

namespace ox::online::logbook {
namespace {
constexpr double day = 86400, known_for_s = 30 * day, not_known_for_s = day;
constexpr size_t most_known = 1000, most_waiting = 5;
constexpr char kept_as[] = "callbook";

bool is_key(const std::string& password) {  // one that HamQTH gives out in place of a password
    return password.starts_with("hqk_");
}
// What is asked about "F/1Q0ABC/P", too.
std::string base_of(const std::string& call) {
    std::string longest;
    for (size_t at = 0; at <= call.size();) {
        const size_t end = std::min(call.find('/', at), call.size());
        if (end - at > longest.size()) longest = call.substr(at, end - at);
        at = end + 1;
    }
    return longest;
}
}  // namespace

Person read_person(const std::string& body, const std::string& call) {
    const auto answer = read_json(body);
    if (!answer || !answer->is_object()) return {};
    std::string its = text_of(*answer, "callsign", 20);
    std::transform(its.begin(), its.end(), its.begin(), [](unsigned char c) { return std::toupper(c); });
    if (its != call) return {};
    Person p{text_of(*answer, "nick", 40), text_of(*answer, "qth", 60), ""};
    if (p.name.empty()) p.name = text_of(*answer, "name", 40);
    const json place = answer->contains("location") ? (*answer)["location"] : json();
    const std::string grid = text_of(place, "grid", 8);
    if (grid_position(grid)) p.grid = grid;
    return p;
}

Callbook::Callbook(Online& online, const Logins& logins, std::function<void()> changed)
    : online_(online), logins_(logins), changed_(std::move(changed)) {
    const auto kept = online_.card().read(kept_as);
    if (!kept || !kept->value.is_object()) return;
    for (const auto& [call, p] : kept->value.items())
        known_[call] = {text_of(p, "name", 40), text_of(p, "qth", 60), text_of(p, "grid", 8),
                        number_of(p, "time").value_or(0)};
}

bool Callbook::has_login() const {
    const std::string password = logins_.get("hamqth.password");
    return is_key(password) || (!password.empty() && logins_.has("hamqth.user"));
}

void Callbook::login_changed() {
    token_.clear();
    refused_ = logged_in_again_ = false;
}

json Callbook::look_up(const std::string& asked) {
    const std::string call = base_of(asked);
    if (!is_callsign(call) || !has_login()) return json::object();
    const double now = online_.clock().now();
    if (const auto it = known_.find(call); it != known_.end()) {
        const Person& p = it->second;
        const bool empty = p.name.empty() && p.qth.empty();
        if (p.time + (empty ? not_known_for_s : known_for_s) > now) {
            if (empty) return json::object();
            // Somebody who is on the way isn't at home.
            const bool at_home = call == asked;
            return {{"name", p.name}, {"qth", at_home ? p.qth : ""}, {"grid", at_home ? p.grid : ""}};
        }
    }
    const bool coming =
        call == asking_for_ || std::find(waiting_.begin(), waiting_.end(), call) != waiting_.end();
    if (refused_ || coming) return json::object();
    waiting_.push_back(call);
    if (waiting_.size() > most_waiting) waiting_.pop_front();
    next();
    return json::object();
}

void Callbook::next() {
    if (refused_) waiting_.clear();
    if (asking_ || waiting_.empty()) return;
    asking_ = true;
    const std::string password = logins_.get("hamqth.password");
    if (is_key(password)) token_ = password, token_until_ = online_.clock().now() + day;
    if (token_.empty() || token_until_ < online_.clock().now()) return log_in();
    asking_for_ = waiting_.front();
    waiting_.pop_front();
    ask(asking_for_);
}

// One login is good for an hour.
void Callbook::log_in() {
    const json login{{"callsign", logins_.get("hamqth.user")}, {"password", logins_.get("hamqth.password")}};
    online_.fetcher().ask({.site = "hamqth_names",
                           .path = "/api/v2/login",
                           .body = login.dump(-1, ' ', false, json::error_handler_t::replace),
                           .type = "application/json"},
                          [this](const Reply& r) {
                              const json answer = read_json(r.body).value_or(nullptr);
                              token_ = r.how == How::ok ? text_of(answer, "token", 2000) : "";
                              const double lasts = number_of(answer, "expiresIn").value_or(0);
                              token_until_ = online_.clock().now() + std::clamp(lasts - 60, 0.0, day);
                              refused_ = r.status == 401 || r.status == 403;
                              if (refused_) log_warning("HamQTH refused the username or the password");
                              asking_ = false;
                              if (token_.empty() || lasts <= 60)
                                  waiting_.clear();
                              else
                                  next();
                              return refused_ || !token_.empty();
                          });
}

void Callbook::ask(const std::string& call) {
    online_.fetcher().ask({.site = "hamqth_names",
                           .path = "/api/v2/callbook/" + call + "?app=OX62",
                           .headers = {"Authorization: Bearer " + token_}},
                          [this](const Reply& r) { return answered(r); });
}

bool Callbook::answered(const Reply& r) {
    const std::string call = std::exchange(asking_for_, "");
    asking_ = false;
    if (r.status == 401) {
        // The hour can have been shorter than it said. But that's only tried once.
        token_.clear();
        refused_ = is_key(logins_.get("hamqth.password")) || std::exchange(logged_in_again_, true);
        if (!refused_) waiting_.push_front(call);
        next();
        return true;
    }
    logged_in_again_ = false;
    if (r.how != How::ok && !r.gone()) {
        waiting_.clear();
        return false;
    }
    Person p = r.gone() ? Person() : read_person(r.body, call);
    p.time = online_.clock().now();
    known_[call] = std::move(p);
    keep();
    changed_();
    next();
    return true;
}

// The newest ones, here and on the card.
void Callbook::keep() {
    while (known_.size() > most_known)
        known_.erase(std::min_element(known_.begin(), known_.end(), [](const auto& a, const auto& b) {
            return a.second.time < b.second.time;
        }));
    json all = json::object();
    for (const auto& [call, p] : known_)
        all[call] = {{"name", p.name}, {"qth", p.qth}, {"grid", p.grid}, {"time", p.time}};
    online_.card().write(kept_as, {online_.clock().now(), all});
}

std::string Callbook::message() const {
    return refused_ ? "HamQTH refused the username or the password." : "";
}
}  // namespace ox::online::logbook
