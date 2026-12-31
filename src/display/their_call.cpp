#include "their_call.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace ox {
// Within these it's still the same station. One that was read belongs to what the filter let through, also
// after you've answered: 500 Hz further on somebody else sends.
constexpr double near_hz = 1000, near_read_hz = 300;

static bool has_word(const std::string& text, const char* wanted) {
    std::istringstream words(text);
    for (std::string word; words >> word;)
        if (word == wanted) return true;
    return false;
}

static bool ends(const std::string& text) {
    return has_word(text, "73") || has_word(text, "SK");
}

// Without "/P" and what else can stand beside it: the longest part.
static std::string bare(const std::string& call) {
    std::istringstream parts(call);
    std::string longest;
    for (std::string part; std::getline(parts, part, '/');)
        if (part.size() > longest.size()) longest = part;
    return longest;
}

void TheirCall::forget(const json& read) {
    whom_ = {};
    from_ = From::nobody;
    over_ = unfinished_ = false;
    old_ = read;
}

const Whom& TheirCall::follow(const Now& now) {
    last_ = now.from;
    here_ = now.activity;
    if (here_ != not_here_) not_here_.clear();
    const double away = std::abs(now.hz - hz_);
    const bool was_read = from_ == From::read || from_ == From::sent;
    if ((from_ != From::nobody || called_) && away > (was_read ? near_read_hz : near_hz)) {
        forget(now.from);
        called_ = false;
    }
    if (from_ == From::activity && whom_.call != here_) forget(away > near_read_hz ? now.from : old_);

    const std::string call = field(now.from, "call", ""), how = field(now.from, "how", "");
    const bool certain = field(now.from, "certain", false);
    const double time = field(now.from, "time", 0.);
    if (unfinished_ && now.live && call != whom_.call) forget(old_);  // "DL0CALL 5NN": they were called

    const bool old = call == field(old_, "call", "") && time == field(old_, "time", 0.);
    const bool counts = !call.empty() && call.size() <= 15 && !old && bare(call) != bare(now.mine) &&
                        (how != "alone" || called_);
    if (counts && call == whom_.call) {
        whom_.certain |= certain || time != time_;  // read again, though the dial or a silence came between
        unfinished_ &= !whom_.certain;
        time_ = time;
    } else if (counts) {
        // While a contact lasts nobody else takes their place, unless somebody calls CQ here: then it's over.
        // What you typed stays in any case.
        const bool stays = from_ == From::sent || from_ == From::activity;
        const bool free =
            from_ == From::nobody || from_ == From::read || over_ || (stays && certain && how == "cq");
        if (free) {
            whom_ = {call, certain};
            from_ = From::read;
            hz_ = now.hz;
            time_ = time;
            over_ = false;
            unfinished_ = how == "alone" && !certain;
        }
    }
    if (from_ == From::nobody && !here_.empty() && here_ != not_here_ && bare(here_) != bare(now.mine)) {
        whom_ = {here_, true};
        from_ = From::activity;
        hz_ = now.hz;
    }
    return whom_;
}

void TheirCall::typed(const std::string& call, double hz) {
    forget(last_);
    if (call.empty()) {
        not_here_ = here_;
        return;
    }
    whom_ = {call, true};
    from_ = From::typed;
    hz_ = hz;
}

void TheirCall::sent(const std::string& text, const std::string& his, double hz) {
    if (ends(text)) old_ = last_;  // whoever broke in during the contact has to send again
    if (his.empty()) {
        if (ends(text)) over_ = from_ != From::nobody;
        if (!has_word(text, "CQ") && !has_word(text, "TEST")) return;
        forget(last_);
        called_ = true;
        not_here_ = here_;
        hz_ = hz;
        return;
    }
    called_ = unfinished_ = false;
    if (from_ != From::typed || whom_.call != his) from_ = From::sent;
    whom_ = {his, true};
    hz_ = hz;
    over_ = ends(text);
}
}  // namespace ox
