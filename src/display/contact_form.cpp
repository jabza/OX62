#include "contact_form.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <utility>

#include "common/bands.hpp"
#include "common/geo.hpp"
#include "common/references.hpp"
#include "display.hpp"
#include "moment.hpp"
#include "screens/keyboard.hpp"
#include "screens/number_pad.hpp"
#include "strongest.hpp"
#include "words.hpp"

namespace ox {
namespace {
// key is Logbook's name for it, and heard_key that in Heard when it's another one.
struct About {
    Fact fact;
    const char *key, *heard_key, *label, *button, *below;  // below: in "More below", or nothing
};
constexpr About all_facts[] = {
    {Fact::call, "call", "call", "Callsign", "Callsign", "callsign"},
    {Fact::rst_sent, "rst_sent", "", "Report sent", "Report", "report sent"},
    {Fact::rst_rcvd, "rst_rcvd", "", "Report received", "Report", "report received"},
    {Fact::signal, "", "signal", "Signal", "Signal", "signal"},
    {Fact::name, "name", "name", "Name", "Name", "name"},
    {Fact::place, "qth", "", "Place", "Place", "place"},
    {Fact::grid, "gridsquare", "grid", "Grid square", "Grid square", "grid square"},
    {Fact::reference, "reference", "", "Their hill or park", "Hill or park", "their hill or park"},
    {Fact::my_reference, "my_reference", "", "Your hill or park", "Hill or park", "your hill or park"},
    {Fact::note, "notes", "note", "Note", "Note", "note"},
    {Fact::frequency, "hz", "hz", "Frequency or band", "Frequency", "frequency"},
    {Fact::mode, "mode_name", "mode", "Mode", "Mode", "mode"},
    {Fact::power, "tx_pwr", "", "Power", "Power", "power"},
    {Fact::my_call, "station_callsign", "", "Your callsign", "Your callsign", ""},
    {Fact::my_grid, "my_gridsquare", "", "Your grid square", "Your grid", ""},
    {Fact::date, "qso_date", "", "Date", "Date", "date"},
    {Fact::time, "time_on", "", "Time", "Time", "time"},
    {Fact::card_sent, "qslsdate", "", "Paper card sent", "Paper card", ""},
    {Fact::card_rcvd, "qslrdate", "", "Paper card received", "Paper card", ""},
};
const About& about(Fact fact) {
    return *std::find_if(std::begin(all_facts), std::end(all_facts),
                         [fact](const About& a) { return a.fact == fact; });
}

// The bands the ring steps through. Logbook knows all of ADIF's.
constexpr struct {
    const char* name;
    double from_mhz, to_mhz;
} ring_bands[] = {
    {"160m", 1.8, 2},      {"80m", 3.5, 4},    {"60m", 5.06, 5.45},     {"40m", 7, 7.3},
    {"30m", 10.1, 10.15},  {"20m", 14, 14.35}, {"17m", 18.068, 18.168}, {"15m", 21, 21.45},
    {"12m", 24.89, 24.99}, {"10m", 28, 29.7},  {"6m", 50, 54},          {"4m", 70, 71},
    {"2m", 144, 148},      {"70cm", 420, 450},
};
constexpr int band_count = int(std::size(ring_bands));

bool is_band(const std::string& text) {
    return text.ends_with("m");
}
int band_of(const std::string& frequency) {
    const double mhz = is_band(frequency) ? 0 : std::atof(frequency.c_str());
    for (int i = 0; i < band_count; ++i) {
        const auto& band = ring_bands[i];
        if (frequency == band.name || (mhz >= band.from_mhz && mhz <= band.to_mhz)) return i;
    }
    return -1;
}
double hz_of(const std::string& frequency) {
    return is_band(frequency) ? 0 : std::round(std::atof(frequency.c_str()) * 1e6);
}

constexpr const char* ring_modes[] = {"SSB",   "USB",   "LSB", "CW",  "AM",  "FM",     "RTTY",
                                      "PSK31", "PSK63", "FT8", "FT4", "JS8", "Olivia", "SSTV"};
// "USB" for the radio's "usb-d".
std::string log_mode(const std::string& radio) {
    if (radio == "sam") return "AM";
    if (radio == "wfm") return "FM";
    return capitals(radio.substr(0, radio.find('-')));
}

// How a report is given: 59, 599 or -10.
enum class Report { voice, morse, digital };
Report report_kind(const std::string& mode) {
    for (const char* name : {"USB", "LSB", "SSB", "AM", "FM"})
        if (mode == name) return Report::voice;
    for (const char* name : {"CW", "RTTY", "PSK", "Olivia"})
        if (mode.starts_with(name)) return Report::morse;
    return Report::digital;
}
const char* usual_report(const std::string& mode) {
    const Report kind = report_kind(mode);
    return kind == Report::voice ? "59" : kind == Report::morse ? "599" : "";
}
std::vector<std::string> reports(Report kind) {
    std::vector<std::string> out;
    if (kind == Report::digital) {
        for (int db = -30; db <= 20; ++db) {
            const std::string number = std::to_string(100 + std::abs(db)).substr(1);
            out.push_back((db < 0 ? "-" : "+") + number);
        }
        return out;
    }
    const bool tone = kind == Report::morse;
    for (int readable = tone ? 1 : 3; readable <= 5; ++readable)
        for (int strong = 1; strong <= 9; ++strong)
            out.push_back(std::to_string(readable) + std::to_string(strong) + (tone ? "9" : ""));
    if (!tone) out.insert(out.end(), {"59+10", "59+20"});
    return out;
}

const std::vector<std::string> signals{"S1", "S2", "S3", "S4",    "S5",    "S6",
                                       "S7", "S8", "S9", "S9+10", "S9+20", "S9+40"};
// S9 is -73 dBm and one S unit is 6 dB.
std::string signal_words(double dbm) {
    if (dbm <= -73) return "S" + std::to_string(std::clamp(int(std::lround((dbm + 127) / 6)), 1, 9));
    return dbm < -68 ? "S9" : dbm < -58 ? "S9+10" : dbm < -43 ? "S9+20" : "S9+40";
}

const char* place_word(const std::string& kind) {
    static constexpr std::pair<const char*, const char*> words[] = {
        {"hill", "Hill"},     {"park", "Park"}, {"island", "Island"},         {"nature", "Nature"},
        {"bunker", "Bunker"}, {"lake", "Lake"}, {"history", "History"},       {"tower", "Tower"},
        {"castle", "Castle"}, {"mill", "Mill"}, {"lighthouse", "Lighthouse"},
    };
    for (const auto& [name, word] : words)
        if (kind == name) return word;
    return "Not a known kind, saved as it is";
}

// ---- dates, as they are typed

std::string digits_of(const std::string& text) {
    std::string out;
    for (const char c : text)
        if (c >= '0' && c <= '9') out += c;
    return out;
}
std::string date_typed(std::time_t utc) {
    std::tm t{};
    gmtime_r(&utc, &t);
    char text[32];
    std::strftime(text, sizeof text, "%Y-%m-%d", &t);
    return text;
}
std::string with_dashes(const std::string& digits) {
    if (digits.size() != 8) return "";
    return digits.substr(0, 4) + "-" + digits.substr(4, 2) + "-" + digits.substr(6);
}
std::optional<std::time_t> day_of(const std::string& date) {
    using namespace std::chrono;
    const std::string digits = digits_of(date);
    if (digits.size() != 8) return std::nullopt;
    const year_month_day day{year(std::stoi(digits.substr(0, 4))),
                             month(unsigned(std::stoi(digits.substr(4, 2)))),
                             std::chrono::day(unsigned(std::stoi(digits.substr(6))))};
    if (!day.ok()) return std::nullopt;
    // The radio counts seconds in 32 bits. A day after January 2038 stays one that's still to come.
    using Limits = std::numeric_limits<std::time_t>;
    const int64_t second = int64_t(sys_days(day).time_since_epoch().count()) * 86400;
    return std::time_t(std::clamp<int64_t>(second, Limits::min(), Limits::max() - 86400));
}
std::optional<int> second_of(const std::string& time) {
    const std::string digits = digits_of(time);
    if (digits.size() != 4) return std::nullopt;
    const int hour = std::stoi(digits.substr(0, 2)), minute = std::stoi(digits.substr(2));
    if (hour > 23 || minute > 59) return std::nullopt;
    return (hour * 60 + minute) * 60;
}
std::string why_no_date(const std::string& typed) {
    const auto day = day_of(typed);
    if (!day) return tr("There's no such date. Type it like 2019-05-03.");
    if (typed < "1930") return tr("The logbook goes back to 1930.");
    return *day > utc_now() ? tr("That time is still to come.") : "";
}
std::string date_shown(const std::string& date) {
    const auto day = day_of(date);
    return day ? date_words(*day) : date;
}
// "Tuesday, 2 days ago"
std::string day_words(std::time_t day) {
    static constexpr const char* names[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                            "Thursday", "Friday", "Saturday"};
    const auto days = utc_now() / 86400 - day / 86400;
    const char* name = names[size_t((day / 86400 % 7 + 11) % 7)];  // 1 January 1970 was a Thursday
    const auto ago = [&](int64_t count, const char* one, const char* more) {
        return tr("{1}, {2} ago", {tr(name), count == 1 ? tr(one) : tr(more, {std::to_string(count)})});
    };
    if (days <= 0) return tr("{1}, today", {tr(name)});
    if (days < 60) return ago(days, "1 day", "{1} days");
    if (days < 730) return ago(days / 30, "1 month", "{1} months");
    return ago(days * 100 / 36525, "1 year", "{1} years");
}

bool looks_like_a_callsign(const std::string& text) {
    const auto letter = [](char c) { return c >= 'A' && c <= 'Z'; };
    const auto figure = [](char c) { return c >= '0' && c <= '9'; };
    const auto fits = [&](char c) { return letter(c) || figure(c) || c == '/'; };
    return text.size() >= 3 && text.size() <= 15 && text.front() != '/' && text.back() != '/' &&
           std::ranges::all_of(text, fits) && std::ranges::any_of(text, letter) &&
           std::ranges::any_of(text, figure);
}

// On 11m everybody has a name of their own choice, and no callsign.
bool in_cb(const std::string& frequency) {
    const double hz = hz_of(frequency);
    return hz > 26.5e6 && hz < 27.95e6;
}

// "14.285", or "20m" for the 14 of a paper log. Nothing when it can't be a frequency.
std::string frequency_typed(const std::string& text, bool contact) {
    static constexpr std::pair<const char*, const char*> on_paper[] = {
        {"1.8", "160m"}, {"3.5", "80m"}, {"7", "40m"},  {"10", "30m"}, {"14", "20m"}, {"18", "17m"},
        {"21", "15m"},   {"24", "12m"},  {"28", "10m"}, {"50", "6m"},  {"144", "2m"},
    };
    if (contact)
        for (const auto& [number, band] : on_paper)
            if (text == number) return band;
    // A whole number from 500 on is kHz, apart from the ham bands at 33 and 23 cm.
    const double number = std::atof(text.c_str());
    const bool high = (number >= 902 && number <= 928) || (number >= 1240 && number <= 1300);
    const auto typed = typed_frequency(text, high ? 1300 : 499);
    return typed && typed->hz >= 100'000 ? mhz(double(typed->hz)) : "";
}

std::string trimmed(const std::string& text) {
    const size_t from = text.find_first_not_of(' '), to = text.find_last_not_of(' ');
    return from == text.npos ? "" : text.substr(from, to - from + 1);
}
std::string short_number(double value) {
    char text[32];
    snprintf(text, sizeof text, "%g", value);
    return text;
}

std::vector<Column> columns() {
    return {{28, Column::left, 200, Colour::text},
            {238, Column::left, 164, Colour::accent},
            {418, Column::left, 348, Colour::text_dim}};
}
}  // namespace

std::string other_places(const json& contact, bool mine) {
    const std::string shown = field(contact, mine ? "my_reference" : "reference", "");
    std::string out;
    for (const char* key : {"sota_ref", "pota_ref", "wwff_ref", "iota", "sig_info"}) {
        const std::string one = field(contact, (std::string(mine ? "my_" : "") + key).c_str(), "");
        if (!one.empty() && one != shown && out.find(one) == out.npos) out += (out.empty() ? "" : ", ") + one;
    }
    return out;
}

std::string ContactForm::band() const {
    const int band = band_of(value(Fact::frequency));
    return band < 0 ? "" : ring_bands[band].name;
}

// ---- what is asked

static json the_newest(const std::string& band, int count) {
    return {{"band", band}, {"limit", count}};
}

ContactForm::ContactForm(Display& display, lv_obj_t* parent, Box box, Wish wish,
                         std::function<void()> changed)
    : display_(display),
      wish_(std::move(wish)),
      changed_(changed),
      list_(parent, columns(), box),
      country_(display.services, "Stations", "country_of", changed, {{"calls", json::array()}}) {
    if (!wish_.saved.is_null()) return;
    heard_.emplace(display.services, "Logbook", "heard", changed, the_newest("", 0));
    if (wish_.heard) return;
    auto& s = display.services;
    const std::time_t not_long_ago = utc_now() / 60 * 60 - 6 * 3600;
    worked_.emplace(s, "Logbook", "worked", changed, json{{"calls", json::array()}});
    with_them_.emplace(s, "Logbook", "contacts", changed, the_newest("", 0));
    last_.emplace(s, "Logbook", "contacts", changed, json{{"since", not_long_ago}, {"limit", 1}});
    places_.emplace(s, "Logbook", "summary", changed, json{{"by", "my_reference"}});
    callbook_.emplace(s, "Online", "callbook", changed, json{{"call", ""}});
}

void ContactForm::ask_about_them() {
    const std::string call = value(Fact::call);
    country_.ask({{"calls", call.empty() ? json::array() : json::array({call})}});
    const json& found = country_.row(0);
    country_name_ = field(found, "call", "") == call ? field(found, "name", "") : "";
    if (heard_) heard_->ask(the_newest(band(), 50));
    if (!worked_) return;
    json calls = json::array();
    if (!call.empty()) calls.push_back({{"call", call}, {"country", country_name_}});
    worked_->ask({{"calls", calls}, {"band", band()}, {"mode", value(Fact::mode)}});
    // Without what is added, F0CALL/P is also F0CALL.
    std::string base = call;
    for (size_t at; (at = base.find('/')) != base.npos;)
        base = at > base.size() / 2 ? base.substr(0, at) : base.substr(at + 1);
    json with_them = the_newest("", call.empty() ? 0 : 20);
    with_them["search"] = base;
    with_them_->ask(with_them);
}

// HamQTH is asked once, when you leave the row.
void ContactForm::look_up() {
    const std::string call = value(Fact::call);
    if (callbook_ && looks_like_a_callsign(call)) callbook_->ask({{"call", looked_up_ = call}});
}

// Until there's a callsign the form follows the radio, and from then on it's about that moment.
void ContactForm::follow_radio() {
    if (!wish_.saved.is_null()) return;
    const bool held = wish_.heard ? !typed_.empty() : !value(Fact::call).empty();
    if (held && !radio_.empty()) return;
    const Known& known = display_.known;
    const bool sent_elsewhere = !wish_.heard && known.radio["send_hz"].is_number();
    radio_ = {{"hz", sent_elsewhere ? known.radio["send_hz"] : known.radio["hz"]},
              {"mode", log_mode(known.radio.get("mode", ""))},
              {"watts", known.watts(display_.services)},
              {"here", known.name_here()}};
    if (const auto dbm = strongest_dbm(known.radio.get("hz", 0.))) radio_["dbm"] = *dbm;
    // A clock that nobody has set would write down a wrong day.
    if (!known.clock.known() || !known.clock["set_by"].is_null()) radio_["at"] = utc_now();
}

// ---- what each row says

static std::string text_of(const json& from, const char* key) {
    return field(from, key, "");
}

std::string ContactForm::saved_value(Fact fact) const {
    const json& saved = wish_.saved;
    const auto time = [&](bool date) -> std::string {
        if (!wish_.heard)
            return date ? with_dashes(text_of(saved, "qso_date"))
                        : clock_words(second_of(text_of(saved, "time_on").substr(0, 4)).value_or(0));
        const auto last = field(saved, "last", int64_t(0));
        return date ? date_typed(last) : clock_words(last);
    };
    const auto card = [&](const char* marked, const char* day) -> std::string {
        const std::string mark = text_of(saved, marked), date = with_dashes(text_of(saved, day));
        const bool yes = mark == "Y" || mark == "V";
        return yes && !date.empty() ? date : mark == "N" ? "" : mark;
    };
    switch (fact) {
        case Fact::frequency: {
            const double hz = field(saved, "hz", 0.);
            return hz > 0 ? mhz(hz) : text_of(saved, "band");
        }
        case Fact::signal: {
            const std::string own = text_of(saved, "signal");
            return own.empty() ? text_of(saved, "strength") : own;
        }
        case Fact::date:
            return time(true);
        case Fact::time:
            return time(false);
        case Fact::card_sent:
            return card("qsl_sent", "qslsdate");
        case Fact::card_rcvd:
            return card("qsl_rcvd", "qslrdate");
        case Fact::note:
            if (const std::string note = text_of(saved, wish_.heard ? "note" : "notes"); !note.empty())
                return note;
            return text_of(saved, "comment");
        default:
            return text_of(saved, wish_.heard ? about(fact).heard_key : about(fact).key);
    }
}

// In the newest contact with them, else in HamQTH's list. Somebody away from home is somewhere else today.
std::string ContactForm::found(Fact fact) const {
    const std::string call = value(Fact::call);
    if (call.empty() || !with_them_) return "";
    const bool away = call.find('/') != call.npos;
    if (away && fact != Fact::name) return "";
    if (const json& contacts = (*with_them_)["contacts"]; contacts.is_array())
        for (const json& one : contacts) {
            const std::string theirs = text_of(one, "call"), text = text_of(one, about(fact).key);
            const bool same = theirs == call || (away && call.find(theirs) != call.npos);
            if (same && !theirs.empty() && !text.empty()) return text;
        }
    if (fact == Fact::grid && from_heard_ == call)
        for (const json& one : (*heard_)["heard"])
            if (text_of(one, "call") == call && !text_of(one, "grid").empty()) return text_of(one, "grid");
    if (looked_up_ != call) return "";
    return text_of(**callbook_, fact == Fact::place ? "qth" : fact == Fact::grid ? "grid" : "name");
}

// Still writing down several from the same day.
bool ContactForm::from_another_day() const {
    const std::string day = text_of(wish_.before, "qso_date");
    return !day.empty() && value(Fact::date) != date_typed(utc_now());
}

// What there is before anybody has touched it.
std::string ContactForm::start(Fact fact) const {
    if (!wish_.saved.is_null()) {
        // What was filled in for the wrong callsign goes with it.
        const auto call = typed_.find(Fact::call);
        const json& by_itself = field(wish_.saved, "filled");
        const bool other = call != typed_.end() && call->second != saved_value(Fact::call);
        if (other && by_itself.is_array())
            for (const json& name : by_itself)
                if (name == about(fact).key) return "";
        return saved_value(fact);
    }
    const json &filled = wish_.filled, &before = wish_.before;
    const auto at = field(radio_, "at", int64_t(0));
    const bool several = fact != Fact::date && from_another_day();
    const auto of_before = [&](const char* key) { return text_of(before, key); };
    switch (fact) {
        case Fact::call:
            if (!wish_.heard || filled.contains("call")) return text_of(filled, "call");
            return earlier() ? "" : text_of(radio_, "here");
        case Fact::rst_sent:
        case Fact::rst_rcvd:
            return usual_report(value(Fact::mode));
        case Fact::signal:
            return earlier() || !field(radio_, "dbm").is_number() ? ""
                                                                  : signal_words(field(radio_, "dbm", 0.));
        case Fact::name:
        case Fact::place:
        case Fact::grid: {
            const std::string known = text_of(filled, wish_.heard ? about(fact).heard_key : about(fact).key);
            return known.empty() ? found(fact) : known;
        }
        case Fact::reference:
            return text_of(filled, "reference");
        case Fact::note:  // Heard has no row for a hill or park
            return text_of(filled, wish_.heard ? "reference" : "notes");
        case Fact::my_reference: {
            if (several) return of_before("my_reference");
            // As in your last contact, so an activation is typed once.
            if (earlier() || !last_) return "";
            const json& contacts = (*last_)["contacts"];
            if (!contacts.is_array() || contacts.empty()) return "";
            return text_of(contacts[0], "my_reference");
        }
        case Fact::frequency: {
            if (several) return of_before("frequency");
            const double hz = field(filled, "hz", field(radio_, "hz", 0.));
            return earlier() || hz <= 0 ? "" : mhz(hz);
        }
        case Fact::mode:
            if (several) return of_before("mode");
            if (filled.contains("mode")) return log_mode(text_of(filled, "mode"));
            return earlier() ? "" : text_of(radio_, "mode");
        case Fact::power:
            if (several) return of_before("tx_pwr");
            return earlier() || !field(radio_, "watts").is_number()
                       ? ""
                       : short_number(field(radio_, "watts", 0.));
        case Fact::my_call: {
            if (several) return of_before("station_callsign");
            const std::string call = display_.services.setting("me.call", "");
            return call.empty() ? "" : call + display_.services.setting("me.ending", "");
        }
        case Fact::my_grid:
            return several ? of_before("my_gridsquare") : display_.services.setting("me.grid", "");
        case Fact::date:
            if (before.contains("qso_date")) return of_before("qso_date");
            return at ? date_typed(at) : "";
        case Fact::time:  // of another day it says nothing
            return several || !at || value(Fact::date) != date_typed(at) ? "" : clock_words(at);
        case Fact::card_sent:
        case Fact::card_rcvd:
            return "";
    }
    return "";
}

std::string ContactForm::value(Fact fact) const {
    const auto it = typed_.find(fact);
    return it == typed_.end() ? start(fact) : it->second;
}

std::optional<std::time_t> ContactForm::moment() const {
    const auto day = day_of(value(Fact::date));
    const auto second = second_of(value(Fact::time));
    if (!day || !second) return std::nullopt;
    return *day + *second;
}

bool ContactForm::earlier() const {
    if (!wish_.saved.is_null()) return false;
    // Nobody set its time: it was now when the callsign was typed.
    if (!typed_.contains(Fact::date) && !typed_.contains(Fact::time) && wish_.before.empty()) return false;
    if (const auto when = moment()) return utc_now() - *when > 3600;
    const auto day = day_of(value(Fact::date));
    return day && *day < utc_now() / 86400 * 86400;
}

std::string ContactForm::day() const {
    return date_shown(value(Fact::date));
}
bool ContactForm::today() const {
    return value(Fact::date) == date_typed(utc_now());
}

std::string ContactForm::shown(Fact fact) const {
    const std::string now = value(fact);
    switch (fact) {
        case Fact::frequency:
            return now.empty() || is_band(now) ? now : tr("{1} MHz", {now});
        case Fact::power:
            return now.empty() ? "" : tr("{1} W", {now});
        case Fact::date:
            return date_shown(now);
        case Fact::card_sent:
        case Fact::card_rcvd:
            if (now == "Y" || now == "V") return tr("Yes");
            if (now == "R") return tr("Asked for");
            if (now == "Q") return tr("To be sent");
            return now == "I" ? tr("Doesn't count") : date_shown(now);
        default:
            return now;
    }
}

std::string ContactForm::call_note() const {
    const std::string call = value(Fact::call);
    if (call.empty()) return "";
    if (!wish_.saved.is_null() && !typed_.contains(Fact::call)) {
        const std::string country = text_of(wish_.saved, "country");
        if (!field(wish_.saved, "km").is_number() || !value(Fact::grid).empty()) return country;
        const bool miles = display_.services.setting("system.units", "metric") == "imperial";
        const std::string far = distance(field(wish_.saved, "km", 0.), miles);
        return country.empty() ? far : tr("{1}, {2}", {country, far});
    }
    const json& answer = country_.row(0);
    if (text_of(answer, "call") != call || (wish_.heard && country_name_.empty())) return "";
    if (country_name_.empty()) return tr("No country found. Check it.");
    if (!worked_) return country_name_;

    const auto when = moment();
    const std::string here = band();
    if (const json& contacts = (*with_them_)["contacts"]; when && contacts.is_array())
        for (const json& one : contacts) {
            const auto at = field(one, "at", int64_t(0));
            const bool same = !here.empty() && text_of(one, "call") == call && text_of(one, "band") == here &&
                              text_of(one, "mode_name") == value(Fact::mode);
            if (same && std::abs(at - *when) < 15 * 60) return tr("Saved already at {1}", {clock_words(at)});
        }

    const json& worked = (*worked_)[call.c_str()];
    if (!worked.is_object()) return country_name_;
    const auto with = [&](const std::string& what) { return tr("{1}. {2}", {country_name_, what}); };
    if (field(worked, "new_country", false)) return with(tr("New country"));
    const int times = field(worked, "times", 0);
    if (times <= 0) return country_name_;
    const auto last = field(worked, "last", int64_t(0));
    if (field(worked, "here", false) && !here.empty() && last / 86400 == utc_now() / 86400)
        return with(tr("Contacted today on {1}", {here}));
    const bool this_year = date_typed(last).substr(0, 4) == date_typed(utc_now()).substr(0, 4);
    const std::string day = date_words(last, !this_year);
    if (times == 1) return with(tr("Contacted {1}", {day}));
    const std::string all = with(times == 2 ? tr("Contacted twice, {1}", {day})
                                            : tr("Contacted {1} times, {2}", {thousands(times), day}));
    return width_of(all, Role::list) <= columns()[2].width ? all : with(tr("Last {1}", {day}));
}

std::string ContactForm::note(Fact fact) const {
    const std::string now = value(fact);
    switch (fact) {
        case Fact::call:
            return call_note();
        case Fact::name:
            return !now.empty() && !typed_.contains(fact) && looked_up_ == value(Fact::call) && callbook_ &&
                           now == callbook_->get("name", "")
                       ? tr("filled in from HamQTH")
                       : "";
        case Fact::grid: {
            const auto to = grid_position(now);
            auto from = grid_position(value(Fact::my_grid));
            if (!from) from = grid_position(display_.services.setting("me.grid", ""));
            const bool miles = display_.services.setting("system.units", "metric") == "imperial";
            return to && from ? distance(km_between(*from, *to), miles) : "";
        }
        case Fact::reference:
        case Fact::my_reference:
            return now.empty() ? "" : tr(place_word(kind_of_place(now)));
        case Fact::frequency:
            if (now.empty()) return tr("14.285, or just 20m");
            if (is_band(now)) return "";
            if (const int band = band_of(now); band >= 0) return ring_bands[band].name;
            return wish_.heard || hz_of(now) > 450e6 ? "" : tr("Not a ham band, so it goes to no site.");
        case Fact::date: {
            const auto when = moment(), day = day_of(now);
            if (!day) return "";
            const std::time_t yours = when ? local(*when) : *day;
            if (yours / 86400 == *day / 86400) return day_words(*day);
            return tr("UTC. {1} where you are", {date_words(yours, false)});
        }
        case Fact::time: {
            const auto when = moment();
            if (!when) return tr("UTC");
            if (local(*when) == *when) return tr("UTC, the same as yours");
            return tr("UTC. {1} your time", {clock_words(local(*when))});
        }
        default:
            return "";
    }
}

std::string ContactForm::label(Fact fact) const {
    if (wish_.heard && fact == Fact::call) return tr("Station");
    return wish_.heard && fact == Fact::name ? tr("Their name") : tr(about(fact).label);
}

// A note that has no room beside its row stands in the status line.
bool ContactForm::note_fits(Fact fact) const {
    return width_of(shown(fact), Role::list) <= columns()[1].width &&
           width_of(note(fact), Role::list) <= columns()[2].width;
}

Row ContactForm::row(Fact fact) const {
    Row out{{label(fact), shown(fact), note_fits(fact) ? note(fact) : ""}};
    // What is long goes on over the note.
    if (width_of(out.cells[1], Role::list) > columns()[1].width) {
        out.columns = columns();
        out.columns[1].width = 528;
    }
    return out;
}

void ContactForm::show() {
    follow_radio();
    ask_about_them();
    list_.show(int(wish_.facts.size()), [this](int i) { return row(wish_.facts[size_t(i)]); });
}

Fact ContactForm::chosen() const {
    return wish_.facts[size_t(std::max(list_.chosen(), 0))];
}

std::string ContactForm::count() const {
    return tr("{1} of {2}", {std::to_string(list_.chosen() + 1), std::to_string(wish_.facts.size())});
}

std::string ContactForm::missing() const {
    if (!earlier()) return "";
    std::vector<std::string> what;
    for (const Fact fact : {Fact::time, Fact::frequency, Fact::mode})
        if (value(fact).empty()) what.push_back(tr(about(fact).below));
    if (what.empty()) return "";
    const std::string all = what.size() == 1   ? what[0]
                            : what.size() == 2 ? tr("{1} and {2}", {what[0], what[1]})
                                               : tr("{1}, {2} and {3}", {what[0], what[1], what[2]});
    return tr(wish_.heard ? "An earlier one: add its {1}." : "An earlier contact: add its {1}.", {all});
}

std::string ContactForm::status() const {
    if (const std::string first = missing(); !first.empty()) return first;
    const Fact now = chosen();
    if (now == Fact::reference || now == Fact::my_reference)
        if (const std::string others = other_places(wish_.saved, now == Fact::my_reference); !others.empty())
            return tr("Also {1}, which stays.", {others});
    if (now == Fact::call && value(now).empty() && has_ring())
        return tr("Turn the inner ring for the last ones you heard.");
    if (now != Fact::call && has_ring() && note_fits(now)) return tr("Turn the inner ring to change it.");
    std::string more;
    for (size_t i = size_t(list_.first() + 7); i < wish_.facts.size(); ++i)
        if (const char* word = about(wish_.facts[i]).below; *word)
            more += (more.empty() ? "" : ", ") + tr(word);
    if (!more.empty()) more = tr("More below: {1}", {more});
    if (note_fits(now)) return more;
    const std::string first = note(now);
    return first.empty() || more.empty() ? first + more : tr("{1}. {2}", {first, more});
}

// ---- changing it

bool ContactForm::can(Fact fact) const {
    return only.empty() || std::find(only.begin(), only.end(), fact) != only.end();
}

void ContactForm::set(Fact fact, std::string value) {
    typed_[fact] = std::move(value);
    changed_();
}

bool ContactForm::has_ring(Fact fact) const {
    switch (fact) {
        case Fact::call:
            return !last_heard().empty();
        case Fact::my_reference:
            return !last_places().empty();
        case Fact::name:
        case Fact::place:
        case Fact::grid:
        case Fact::reference:
        case Fact::note:
        case Fact::my_call:
        case Fact::my_grid:
            return false;
        default:
            return true;
    }
}

bool ContactForm::turn(const Turn& turn) {
    if (turn.knob == Knob::inner) return turn_value(chosen(), turn.clicks);
    if (turn.knob != Knob::outer) return false;
    if (chosen() == Fact::call) look_up();
    const int count = int(wish_.facts.size());  // and round to the other end
    list_.choose(((std::max(list_.chosen(), 0) + turn.clicks) % count + count) % count);
    changed_();
    return true;
}

void ContactForm::choose(Fact fact) {
    const auto it = std::find(wish_.facts.begin(), wish_.facts.end(), fact);
    if (it != wish_.facts.end()) list_.choose(int(it - wish_.facts.begin()));
    changed_();
}

std::vector<std::string> ContactForm::last_heard() const {
    std::vector<std::string> out;
    if (!heard_ || wish_.heard || !(*heard_)["heard"].is_array()) return out;
    for (const json& one : (*heard_)["heard"]) {
        const std::string call = text_of(one, "call");
        if (out.size() < 6 && looks_like_a_callsign(call) &&
            std::find(out.begin(), out.end(), call) == out.end())
            out.push_back(call);
    }
    return out;
}

std::vector<std::string> ContactForm::last_places() const {
    std::vector<std::pair<int64_t, std::string>> all;
    for (int i = 0; places_ && i < places_->rows(); ++i)
        if (const std::string name = text_of(places_->row(i), "name"); !name.empty())
            all.emplace_back(field(places_->row(i), "last", int64_t(0)), name);
    std::sort(all.rbegin(), all.rend());
    std::vector<std::string> out;
    for (size_t i = 0; i < std::min<size_t>(all.size(), 5); ++i) out.push_back(all[i].second);
    return out;
}

// One of these, or back to what stood there before.
std::string ContactForm::from_list(Fact fact, const std::vector<std::string>& all, int clicks) {
    const std::string now = value(fact);
    auto at = int(std::find(all.begin(), all.end(), now) - all.begin()) + 1;
    if (at > int(all.size())) {
        before_ring_[fact] = now;
        at = 0;
    }
    at = std::clamp(at + clicks, 0, int(all.size()));
    return at ? all[size_t(at) - 1] : before_ring_[fact];
}

static std::string next_of(const std::vector<std::string>& all, const std::string& now, size_t from,
                           int clicks) {
    const auto it = std::find(all.begin(), all.end(), now);
    if (it == all.end()) return all[from];
    return all[size_t(std::clamp(int(it - all.begin()) + clicks, 0, int(all.size()) - 1))];
}

// "59 001": what was added in a contest stays.
std::string ContactForm::next_report(const std::string& now, int clicks) const {
    const Report kind = report_kind(value(Fact::mode));
    const auto all = reports(kind);
    const size_t space = std::min(now.find(' '), now.size());
    const char* usual = kind == Report::voice ? "59" : kind == Report::morse ? "599" : "-10";
    const auto from = std::find(all.begin(), all.end(), usual) - all.begin();
    return next_of(all, now.substr(0, space), size_t(from), clicks) + now.substr(space);
}

std::string ContactForm::next_band(int clicks) {
    const std::string now = value(Fact::frequency);
    if (!now.empty() && !is_band(now)) frequency_ = now;
    int at = band_of(now);
    if (now.empty()) {  // begins where the radio is
        const int radio = band_of(mhz(display_.known.radio.get("hz", 0.)));
        return ring_bands[std::max(radio, 0)].name;
    }
    if (at < 0) {  // between two bands
        const double mhz = std::atof(now.c_str());
        at = int(std::find_if(std::begin(ring_bands), std::end(ring_bands),
                              [mhz](const auto& band) { return band.from_mhz > mhz; }) -
                 std::begin(ring_bands));
        if (clicks > 0) --at;
    }
    at = std::clamp(at + clicks, 0, band_count - 1);
    // Back on its own band the frequency is there again.
    return band_of(frequency_) == at ? frequency_ : ring_bands[at].name;
}

constexpr std::time_t from_1930 = -1'262'304'000;

void ContactForm::turn_date(int days) {
    const std::time_t today = utc_now() / 86400 * 86400;
    const auto day = day_of(value(Fact::date));
    const std::time_t to =
        day ? std::clamp<std::time_t>(*day + days * std::time_t(86400), from_1930, today) : today;
    date_by_time_ = false;
    set(Fact::date, date_typed(to));
}

// Past midnight it takes the date with it.
void ContactForm::turn_time(int minutes) {
    if (value(Fact::time).empty()) {
        const auto at = field(radio_, "at", int64_t(0));
        const std::string last = from_another_day() ? text_of(wish_.before, "time_on") : "";
        return set(Fact::time, last.empty() ? clock_words(at ? at : utc_now()) : last);
    }
    const auto when = moment();
    if (!when) return;
    const std::time_t to = std::clamp<std::time_t>(*when + minutes * 60, from_1930, utc_now());
    if (to / 86400 != *when / 86400) set(Fact::date, date_typed(to));
    set(Fact::time, clock_words(to));
}

// One that's still to come was yesterday, when nobody has said which day.
void ContactForm::type_time(const std::string& time) {
    if (std::exchange(date_by_time_, false)) typed_.erase(Fact::date);
    const bool any_day = !typed_.contains(Fact::date) && wish_.saved.is_null() && !from_another_day();
    set(Fact::time, time);
    if (const auto when = moment(); any_day && when && *when > utc_now() + 5 * 60) {
        date_by_time_ = true;
        set(Fact::date, date_typed(*when - 86400));
    }
}

// The one it has, in case the ring doesn't know it, and then the usual ones.
std::string ContactForm::next_mode(const std::string& now, int clicks) {
    std::vector<std::string> all{std::begin(ring_modes), std::end(ring_modes)};
    if (mode_.empty()) mode_ = now;
    if (!mode_.empty() && std::find(all.begin(), all.end(), mode_) == all.end())
        all.insert(all.begin(), mode_);
    return next_of(all, now, 0, clicks);
}

// A paper card's day. The first click is today, and there's no day before it was sent.
std::string ContactForm::next_card(const std::string& now, int clicks) const {
    const std::time_t today = utc_now() / 86400 * 86400;
    const auto day = day_of(now);
    return date_typed(day ? std::clamp<std::time_t>(*day + clicks * std::time_t(86400), from_1930, today)
                          : today);
}

bool ContactForm::turn_value(Fact fact, int clicks) {
    if (!can(fact) || !has_ring(fact)) return true;
    const std::string now = value(fact);
    switch (fact) {
        case Fact::call:
            from_heard_ = from_list(fact, last_heard(), clicks);
            set(fact, from_heard_);
            break;
        case Fact::my_reference:
            set(fact, from_list(fact, last_places(), clicks));
            break;
        case Fact::rst_sent:
        case Fact::rst_rcvd:
            set(fact, next_report(now, clicks));
            break;
        case Fact::signal:
            set(fact, next_of(signals, now, 6, clicks));
            break;
        case Fact::frequency:
            set(fact, next_band(clicks));
            break;
        case Fact::mode:
            set(fact, next_mode(now, clicks));
            break;
        case Fact::power:
            set(fact, short_number(std::clamp(std::atof(now.c_str()) + clicks * .5, .5, 1500.)));
            break;
        case Fact::date:
            turn_date(clicks);
            break;
        case Fact::time:
            turn_time(clicks);
            break;
        case Fact::card_sent:
        case Fact::card_rcvd:
            set(fact, next_card(now, clicks));
            break;
        default:
            break;
    }
    return true;
}

Button ContactForm::choice() {
    const Fact fact = chosen();
    if (fact == Fact::mode) return {};
    const std::string name = wish_.heard && fact == Fact::call ? tr("Station") : tr(about(fact).button);
    const bool card = fact == Fact::card_sent || fact == Fact::card_rcvd, empty = value(fact).empty();
    Button out(empty ? tr("Add") : tr("Correct"), name, [this, fact, now = card && empty](const Press&) {
        if (now)
            set(fact, date_typed(utc_now()));
        else
            type(fact);
    });
    if (!can(fact)) out.cannot(why_not);
    return out;
}

void ContactForm::type(Fact fact) {
    TextWish wish;
    wish.title = label(fact);
    wish.text = value(fact);
    wish.least = 0;
    wish.done = [this, fact](const std::string& typed, const Press&) {
        std::string text = trimmed(typed);
        if (fact == Fact::call && looks_like_a_callsign(capitals(text))) text = capitals(text);
        if (fact == Fact::call) from_heard_.clear();
        if (fact == Fact::rst_sent || fact == Fact::rst_rcvd || fact == Fact::signal) text = capitals(text);
        set(fact, text);
    };
    switch (fact) {
        case Fact::call:
            if (wish_.heard || in_cb(value(Fact::frequency))) {
                wish.least = 1;
                wish.most = 31;
                wish.letters = Letters::name;
                wish.help = tr("A callsign or a name, up to {1} letters", {std::to_string(wish.most)});
                break;
            }
            wish.least = 3;
            wish.most = 15;
            wish.letters = Letters::callsign;
            wish.help = tr("3 to 15 letters, digits and /");
            wish.check = [](const std::string& text) {
                return looks_like_a_callsign(text) ? "" : tr("That isn't a callsign.");
            };
            break;
        case Fact::rst_sent:
        case Fact::rst_rcvd:
            wish.most = 12;
            wish.help = tr("A contest number goes behind it: 59 001");
            break;
        case Fact::signal:
            wish.most = 6;
            wish.help = tr("As you heard it: S7, 57 or 45444");
            break;
        case Fact::name:
        case Fact::place:
            wish.most = 31;
            wish.letters = Letters::name;
            wish.help = tr("Up to {1} letters", {std::to_string(wish.most)});
            break;
        case Fact::note:
            wish.most = 63;
            wish.letters = Letters::name;
            wish.help = tr("Up to {1} letters. It's never sent to a site", {std::to_string(wish.most)});
            break;
        case Fact::grid:
        case Fact::my_grid:
            wish.most = 6;
            wish.letters = Letters::capitals;
            wish.help = tr("4 or 6 letters and digits, like IO91WM");
            wish.check = [](const std::string& text) {
                const bool right = text.empty() || (text.size() != 2 && grid_position(text));
                return right ? "" : tr("A grid square looks like this: IO91WM.");
            };
            break;
        case Fact::reference:
        case Fact::my_reference:
            wish.most = 15;
            wish.letters = Letters::reference;
            wish.help = tr("As it's announced, like DE-0123 or G/AB-123");
            break;
        case Fact::my_call:
            wish.most = 15;
            wish.letters = Letters::callsign;
            wish.help = tr("The one you used then");
            break;
        default:
            return type_number(fact);
    }
    ask_text(display_, std::move(wish));
}

void ContactForm::type_number(Fact fact) {
    NumberWish wish;
    wish.now = value(fact);
    wish.done = [this, fact](const std::string& text) { set(fact, text); };
    switch (fact) {
        case Fact::frequency:
            wish.unit = tr("MHz");
            wish.now = is_band(value(fact)) ? "" : value(fact);
            wish.check = [contact = !wish_.heard](const std::string& text) {
                return frequency_typed(text, contact).empty() ? tr("That isn't a frequency.") : "";
            };
            wish.done = [this](const std::string& text) {
                set(Fact::frequency, frequency_typed(text, !wish_.heard));
            };
            break;
        case Fact::power:
            wish.unit = tr("W");
            wish.most = 6;
            wish.can_be_empty = true;
            wish.check = [](const std::string& text) {
                const double watts = std::atof(text.c_str());
                return watts > 0 && watts <= 10'000 ? "" : tr("That power isn't right.");
            };
            wish.done = [this](const std::string& text) {
                set(Fact::power, text.empty() ? "" : short_number(std::atof(text.c_str())));
            };
            break;
        case Fact::time:
            wish.unit = tr("UTC");
            wish.form = "00:00";
            wish.most = 5;
            wish.check = [](const std::string& text) {
                return second_of(text) ? "" : tr("There's no such time.");
            };
            wish.done = [this](const std::string& text) {
                type_time(clock_words(second_of(text).value_or(0)));
            };
            break;
        default:  // the days
            wish.unit = tr("year, month, day");
            wish.form = "0000-00-00";
            wish.most = 10;
            wish.can_be_empty = fact != Fact::date;
            wish.check = why_no_date;
            wish.done = [this, fact](const std::string& text) {
                if (fact == Fact::date) date_by_time_ = false;
                set(fact, with_dashes(digits_of(text)));
            };
            break;
    }
    ask_number(display_, std::move(wish));
}

// ---- handing it on

void ContactForm::saved(json now) {
    wish_.saved = std::move(now);
}

bool ContactForm::differs(Fact fact) const {
    if (!wish_.saved.is_null()) return value(fact) != saved_value(fact);
    const auto it = typed_.find(fact);
    return it != typed_.end() && it->second != start(fact);
}

bool ContactForm::touched() const {
    return std::any_of(wish_.facts.begin(), wish_.facts.end(), [this](Fact fact) { return differs(fact); });
}

json ContactForm::given() const {
    json out = json::object();
    const bool all = wish_.saved.is_null();
    const bool when = differs(Fact::date) || differs(Fact::time);
    for (const Fact fact : wish_.facts) {
        const std::string now = value(fact);
        const bool is_time = fact == Fact::date || fact == Fact::time;
        // What Logbook would fill in about you is said even when it's empty: somebody emptied it.
        const bool mine = fact == Fact::my_reference || fact == Fact::my_call || fact == Fact::my_grid;
        if (all ? now.empty() && !mine : !(is_time ? when : differs(fact))) continue;
        switch (fact) {
            case Fact::frequency:
                if (is_band(now))
                    out["band"] = now;
                else
                    out["hz"] = int64_t(hz_of(now));
                break;
            case Fact::mode:
                out["mode"] = now;
                break;
            case Fact::date:
                out["qso_date"] = digits_of(now);
                break;
            case Fact::time: {
                // To the second, when it wasn't typed.
                const auto at = field(radio_, "at", int64_t(0));
                const int second = all && at && clock_words(at) == now ? int(at % 60) : 0;
                out["time_on"] = digits_of(now) + std::to_string(100 + second).substr(1);
                break;
            }
            case Fact::card_sent:
            case Fact::card_rcvd:
                out[fact == Fact::card_sent ? "qsl_sent" : "qsl_rcvd"] = now.empty() ? "N" : "Y";
                out[about(fact).key] = digits_of(now);
                break;
            default:
                out[wish_.heard ? about(fact).heard_key : about(fact).key] = now;
        }
    }
    if (all && !wish_.heard)
        // So that they go again when the callsign turns out to be another one.
        for (const Fact fact : {Fact::name, Fact::place, Fact::grid})
            if (!typed_.contains(fact) && !wish_.filled.contains(about(fact).key) && !found(fact).empty())
                out["filled"].push_back(about(fact).key);
    const auto begun = moment();
    if (all && !wish_.heard && radio_.contains("at") && begun && utc_now() - *begun < 3600)
        out["at_off"] = utc_now();
    return out;
}

json ContactForm::carry() const {
    if (!earlier() || today()) return json::object();
    json out{
        {"frequency", value(Fact::frequency)}, {"mode", value(Fact::mode)}, {"tx_pwr", value(Fact::power)}};
    out["qso_date"] = value(Fact::date);
    out["time_on"] = value(Fact::time);
    out["station_callsign"] = value(Fact::my_call);
    out["my_gridsquare"] = value(Fact::my_grid);
    out["my_reference"] = value(Fact::my_reference);
    return out;
}

json ContactForm::draft() const {
    json typed = json::object();
    for (const auto& [fact, text] : typed_) typed[std::to_string(int(fact))] = text;
    return {{"typed", typed}, {"radio", radio_}, {"filled", wish_.filled}, {"before", wish_.before}};
}

void ContactForm::go_on_with(const json& draft) {
    const json& typed = field(draft, "typed");
    if (!typed.is_object()) return;
    for (const Fact fact : wish_.facts)
        if (const json& text = field(typed, std::to_string(int(fact)).c_str()); text.is_string())
            typed_[fact] = text.get<std::string>();
    if (!wish_.saved.is_null()) return;
    radio_ = draft.value("radio", json::object());
    wish_.filled = draft.value("filled", json::object());
    wish_.before = draft.value("before", json::object());
}
}  // namespace ox
