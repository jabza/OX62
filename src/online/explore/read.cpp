#include "read.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <span>

#include "../countries.hpp"
#include "../hostile.hpp"
#include "common/bands.hpp"

namespace ox::online::explore {
namespace {
constexpr double minute = 60, day = 86400;
constexpr double broadcast_kw = 150, coast_kw = 1, beacon_kw = 0.002, volmet_kw = 5, special_kw = 10,
                 aircraft_kw = 1, ham_kw = 0.1;
constexpr double aircraft_km = 1500;  // about how far away they and their ground stations are

// Where hams are: a few places for each part of the world.
constexpr Position ham_places[] = {{52, 0},    {51, 10},   {42, 12},   {55, 37},  {40, -80},  {35, -98},
                                   {37, -121}, {-23, -47}, {-34, -59}, {36, 139}, {-35, 149}, {-27, 28}};

struct Kind {
    const char *kind, *hears, *page;
    int unusual;
};
constexpr Kind chart{"air_sea", "A weather chart, as tones", "signals/weather-fax", 4};
constexpr Kind beacon{"morse", "A beacon, in Morse", "things-to-hear/beacons", 4};
constexpr Kind aircraft_radio{"air_sea", "Pilots and controllers", "things-to-hear/ocean-flights", 4};
constexpr Kind coast_radio{"air_sea", "A coast station", "things-to-hear/ships", 4};

// Where aircraft and ships talk, in kHz, by the ITU's table of frequencies. The lists don't say which of the
// two a station is for.
struct Khz {
    int from, to;
};
constexpr Khz aircraft_bands[] = {{2850, 3155},   {3400, 3500},   {4650, 4750},   {5450, 5730},
                                  {6525, 6765},   {8815, 9040},   {10005, 10100}, {11175, 11400},
                                  {13200, 13360}, {15010, 15100}, {17900, 18030}, {21924, 22000},
                                  {23200, 23350}};
constexpr Khz ship_bands[] = {{1605, 2850},   {4063, 4438},   {6200, 6525},   {8100, 8815},
                              {12230, 13200}, {16360, 17410}, {18780, 18900}, {19680, 19800},
                              {22000, 22855}, {25070, 25210}, {26100, 26175}};

bool is_in(std::span<const Khz> bands, double hz) {
    return std::any_of(bands.begin(), bands.end(),
                       [&](const Khz& b) { return hz >= b.from * 1e3 && hz < b.to * 1e3; });
}

std::vector<Position> place_of(const std::string& iso) {
    const Country* c = country_by_code(iso);
    return c ? std::vector{c->middle} : std::vector<Position>{};
}

// The frequencies of a row that are on now. Those that the radio can't make into sound don't count.
std::vector<json> on_now(const json& row) {
    std::vector<json> all;
    for (const json& f : list_of(row, "freqs")) {
        const auto hz = number_of(f, "hz");
        if (hz && can_receive(std::llround(*hz)) && is_true(f, "on") && !is_true(f, "digital"))
            all.push_back(f);
    }
    return all;
}

Idea begin(const json& row, const std::string& kind, const std::vector<json>& freqs) {
    Idea i;
    i.kind = kind;
    i.id = text_of(row, "id", 80);
    i.name = text_of(row, "name", 60);
    i.text = text_of(row, "text", 300);
    i.iso = text_of(row, "iso", 2);
    i.country = text_of(row, "country", 40);
    i.from = place_of(i.iso);
    if (freqs.empty()) return i;
    i.mode = text_of(freqs[0], "mode", 5);
    for (const json& f : freqs)
        if (text_of(f, "mode", 5) == i.mode) i.choices.push_back(std::llround(*number_of(f, "hz")));
    return i;
}

// When a programme ends, out of its minute of the day.
double end_of(const json& freq, double now) {
    const double stop = number_of(freq, "stop").value_or(-1), start = number_of(freq, "start").value_or(-1);
    if (stop < 0 || stop > 1440 || (start == 0 && stop == 1440)) return 0;
    const double today = std::floor(now / day) * day + stop * minute;
    return today > now ? today : today + day;
}

std::string with(const std::string& a, const std::string& b) {
    return a.empty() ? b : b.empty() ? a : a + b;
}

bool has(const std::string& text, std::initializer_list<const char*> any) {
    return std::any_of(any.begin(), any.end(),
                       [&](const char* w) { return text.find(w) != std::string::npos; });
}

// Nothing for what ears make no sense of. The markers of the Russian navy are a special station already.
const Kind* utility_kind(const std::string& name, const json& freq) {
    const double hz = number_of(freq, "hz").value_or(0);
    if (has(name, {"RTTY", "FSK", "HFDL", "DSC", "Channel Marker"})) return nullptr;
    if (has(name, {"Fax"})) return &chart;
    if (has(name, {"Beacon"})) return &beacon;
    if (is_in(aircraft_bands, hz)) return &aircraft_radio;
    return is_in(ship_bands, hz) ? &coast_radio : nullptr;
}

// "Shannon Aeradio B": one station, that has a letter for each group of its frequencies.
std::string without_letter(const std::string& name) {
    const size_t n = name.size();
    const bool letter = n > 2 && name[n - 2] == ' ' && name[n - 1] >= 'A' && name[n - 1] <= 'Z';
    return letter ? name.substr(0, n - 2) : name;
}
}  // namespace

bool can_receive(int64_t hz) {
    return (hz >= 500'000 && hz <= 54'000'000) || (hz >= 87'500'000 && hz <= 137'000'000);
}

Ideas from_broadcasts(const json& find, double now) {
    Ideas all;
    for (const json& row : list_of(find, "rows")) {
        const std::vector<json> on = on_now(row);
        if (on.empty()) continue;
        Idea i = begin(row, "station", on);
        const std::string language = text_of(on[0], "lang", 30), target = text_of(on[0], "target", 30);
        i.hears = with(language.empty() ? "A radio station" : "In " + language,
                       target.empty() ? "" : ", for " + target);
        // A sender in another country has its own place.
        if (const std::string site = text_of(on[0], "site_iso", 2); !site.empty()) i.from = place_of(site);
        i.kilowatts = broadcast_kw;
        i.until = end_of(on[0], now);
        i.unusual = 1;
        i.page = "things-to-hear/shortwave-stations";
        all.push_back(std::move(i));
    }
    return all;
}

Ideas from_utility(const json& find) {
    std::map<std::string, Idea> by_id;
    for (const json& row : list_of(find, "rows")) {
        const std::string name = text_of(row, "name", 60);
        std::vector<json> on = on_now(row);
        const Kind* kind = on.empty() ? nullptr : utility_kind(name, on[0]);
        if (!kind) continue;
        std::erase_if(on, [&](const json& f) { return utility_kind(name, f) != kind; });
        Idea i = begin(row, kind->kind, on);
        i.name = without_letter(name);
        i.id = i.name + "/" + text_of(row, "itu", 5);
        i.hears = kind->hears;
        i.page = kind->page;
        i.unusual = kind->unusual;
        i.app = kind == &chart ? "weather" : "";
        i.kilowatts = kind == &beacon ? beacon_kw : coast_kw;
        const auto [known, is_new] = by_id.try_emplace(i.id, i);
        if (!is_new && known->second.mode == i.mode)
            known->second.choices.insert(known->second.choices.end(), i.choices.begin(), i.choices.end());
    }
    Ideas all;
    for (auto& [id, i] : by_id) all.push_back(std::move(i));
    return all;
}

Ideas from_digital(const json& find) {
    static const std::map<std::string, const char*> pages{
        {"FT8", "signals/ft8"},       {"FT4", "signals/ft8"},     {"JS8", "signals/js8-wspr"},
        {"WSPR", "signals/js8-wspr"}, {"PSK31", "signals/psk31"}, {"Olivia", "signals/olivia"}};
    // Not the rarest first, as with the others: where nearly nobody is, there is mostly nothing to hear.
    static const std::map<std::string, int> busy{{"FT8", 5}, {"WSPR", 4},  {"FT4", 3},
                                                 {"JS8", 2}, {"PSK31", 1}, {"Olivia", 0}};
    Ideas all;
    for (const json& row : list_of(find, "rows")) {
        const std::string name = text_of(row, "name", 20);
        const auto page = pages.find(name);
        if (page == pages.end()) continue;
        for (const json& f : on_now(row)) {
            const int64_t hz = std::llround(*number_of(f, "hz"));
            const std::string band = band_title(hz, 2);
            Idea i = begin(row, "digital", {f});
            i.id = name + ":" + band;
            i.name = name + ", " + band;
            i.hears = "Digital signals with callsigns";
            i.from = {std::begin(ham_places), std::end(ham_places)};
            i.kilowatts = ham_kw;
            i.unusual = busy.at(name);
            i.app = "digital";
            i.page = page->second;
            all.push_back(std::move(i));
        }
    }
    return all;
}

Ideas from_special(const json& special) {
    static const std::map<std::string, Kind> kinds{
        {"numbers", {"mystery", "A number station", "things-to-hear/number-stations", 9}},
        {"marker", {"mystery", "A marker that holds its place", "things-to-hear/number-stations", 7}},
        {"military", {"mystery", "Military", "", 6}},
        {"other", {"mystery", "Something special", "", 5}},
        {"time", {"time", "Seconds, and the exact time", "things-to-hear/time-signals", 4}}};
    Ideas all;
    for (const json& row : list_of(special, "stations")) {
        const auto kind = kinds.find(text_of(row, "kind", 10));
        const std::vector<json> on = on_now(row);
        if (kind == kinds.end() || on.empty()) continue;
        const Kind& k = kind->second;
        Idea i = begin(row, k.kind, on);
        i.id = "special:" + std::to_string(static_cast<int>(number_of(row, "id").value_or(0))) + ":" + i.name;
        i.hears = k.hears;
        i.page = has(i.name, {"Buzzer"})         ? "things-to-hear/the-buzzer"
                 : has(i.name, {"pirate"})       ? "things-to-hear/pirates"
                 : has(i.name, {"beacon chain"}) ? "things-to-hear/beacons"
                                                 : k.page;
        i.kilowatts = special_kw;
        i.unusual = k.unusual;
        if (text_of(row, "when", 10) == "on") i.until = number_of(row, "stop").value_or(0);
        all.push_back(std::move(i));
    }
    return all;
}

Ideas from_volmet(const json& volmet) {
    Ideas all;
    if (!volmet.is_array()) return all;
    for (const json& row : volmet) {
        std::vector<json> now;  // it takes turns with others, and next is 0 while it's its own
        for (const json& f : on_now(row))
            if (number_of(f, "next").value_or(1) == 0) now.push_back(f);
        if (now.empty()) continue;
        Idea i = begin(row, "air_sea", now);
        i.id = "volmet:" + i.name;
        i.name += " Volmet";
        i.hears = "The weather at airports";
        i.kilowatts = volmet_kw;
        i.unusual = 3;
        i.page = "things-to-hear/pilot-weather";
        all.push_back(std::move(i));
    }
    return all;
}

Ideas from_aircraft(const json& aircraft, const std::optional<Position>& home) {
    Ideas all;
    for (const json& family : list_of(aircraft, "families")) {
        // The weather comes from from_volmet(), which knows whose turn it is. Rescuers are mostly silent.
        const std::string kind = text_of(family, "kind", 10);
        if (!is_true(family, "here") || kind == "volmet" || kind == "common") continue;
        Idea i;
        i.kind = "air_sea";
        i.id = "aircraft:" + text_of(family, "code", 20);
        i.name = text_of(family, "name", 40);
        i.hears = "Pilots and controllers";
        i.mode = "usb";
        for (const json& f : list_of(family, "freqs"))
            if (const auto hz = number_of(f, "hz"); hz && can_receive(std::llround(*hz)))
                i.choices.push_back(std::llround(*hz));
        if (i.choices.empty()) continue;
        // They are anywhere around, so it's tried to the north, south, east and west.
        const double away = aircraft_km / 111;
        if (home && std::abs(home->lat) < 75) {
            const double east = away / std::cos(home->lat * M_PI / 180);
            i.from = {{std::min(home->lat + away, 89.0), home->lon},
                      {std::max(home->lat - away, -89.0), home->lon},
                      {home->lat, std::remainder(home->lon + east, 360)},
                      {home->lat, std::remainder(home->lon - east, 360)}};
        }
        i.kilowatts = aircraft_kw;
        i.unusual = 3;
        i.page = "things-to-hear/ocean-flights";
        all.push_back(std::move(i));
    }
    return all;
}

Ideas from_local(const json& local) {
    Ideas all;
    for (const json& s : list_of(local, "stations")) {
        const auto hz = number_of(s, "hz");
        if (!hz || !can_receive(std::llround(*hz)) || !is_true(s, "on")) continue;
        Idea i;
        i.kind = "local";
        i.hz = std::llround(*hz);
        i.choices = {i.hz};
        i.name = text_of(s, "name", 60);
        i.id = "local:" + std::to_string(i.hz);
        i.mode = text_of(s, "mode", 5);
        i.hears = i.mode == "am" ? "A station near you, on AM" : "A station near you";
        i.bars = static_cast<int>(std::clamp(number_of(s, "bars").value_or(1), 1.0, 4.0));
        i.page = i.mode == "am" ? "the-bands/medium-wave" : "the-bands/fm-radio";
        all.push_back(std::move(i));
    }
    std::stable_sort(all.begin(), all.end(), [](const Idea& a, const Idea& b) { return a.bars > b.bars; });
    if (all.size() > 2) all.resize(2);
    return all;
}

Ideas from_reports(const json& activity, const json& countries) {
    std::map<std::string, const json*> owners;
    if (countries.is_array())
        for (const json& c : countries) owners[text_of(c, "call", 16)] = &c;
    Ideas all;
    if (!activity.is_array()) return all;
    for (const json& r : activity) {
        const auto hz = number_of(r, "hz");
        const std::string call = text_of(r, "call", 12), kind = text_of(r, "kind", 12),
                          mode = text_of(r, "mode", 8);
        if (!hz || call.empty() || !can_receive(std::llround(*hz))) continue;
        Idea i;
        i.kind = mode == "cw" ? "morse" : mode == "digital" ? "digital" : "voice";
        i.id = "report:" + call;
        i.name = call;
        i.mode = mode == "digital" ? "usb-d" : mode;
        i.choices = {std::llround(*hz)};
        i.text = text_of(r, "note", 80);
        i.kilowatts = ham_kw;
        if (const auto owner = owners.find(call); owner != owners.end()) {
            i.country = text_of(*owner->second, "name", 40);
            i.iso = text_of(*owner->second, "iso", 2);
            const auto lat = number_of(*owner->second, "lat"), lon = number_of(*owner->second, "lon");
            if (lat && lon) i.from = {{*lat, *lon}};
        }
        const std::string place = text_of(r, "place", 40);
        i.hears = kind.empty() ? with("A ham", i.country.empty() ? "" : " in " + i.country)
                               : "A ham at a " + with(kind, place.empty() ? "" : ": " + place);
        i.unusual = kind.empty() ? 2 : 5;
        i.page = kind.empty() ? "things-to-hear/ham-talk" : "ham-radio/hills-and-parks";
        all.push_back(std::move(i));
    }
    return all;
}

Ideas from_ham_bands(int region) {
    Ideas all;
    const auto add = [&](const std::string& band, const char* kind, int64_t hz, const std::string& mode) {
        const bool morse = kind == std::string("morse");
        Idea i;
        i.kind = kind;
        i.id = kind + (":" + band);
        i.name = (morse ? "Morse, " : "Ham voices, ") + band;
        i.hears = morse ? "Hams talking in Morse" : "Hams talking to each other";
        i.mode = mode;
        i.choices = {hz};
        i.from = {std::begin(ham_places), std::end(ham_places)};
        i.kilowatts = ham_kw;
        i.app = morse ? "morse" : "";
        i.page = morse ? "signals/morse" : "things-to-hear/ham-talk";
        all.push_back(std::move(i));
    };
    for (const Band& b : bands(region))
        if (b.kind == Use::phone && b.ham_button && group_of(b.start_mode) == Group::voice)
            add(b.name, "voice", b.start_hz, mode_name(b.start_mode));
    for (const ox::Part& p : ham_plan(region)) {
        const std::string band = band_title(p.from_hz, region);
        const bool first =
            std::none_of(all.begin(), all.end(), [&](const Idea& i) { return i.id == "morse:" + band; });
        if (p.use == Use::cw && first && can_receive(p.from_hz))
            add(band, "morse", p.from_hz + std::min<int64_t>((p.to_hz - p.from_hz) / 2, 20'000), "cw");
    }
    return all;
}

std::string language_of(const std::string& cc) {
    static const std::map<std::string, const char*> languages{
        {"AE", "Arabic"},    {"AR", "Spanish"},    {"AT", "German"},    {"BE", "Dutch"},
        {"BG", "Bulgarian"}, {"BR", "Portuguese"}, {"BY", "Russian"},   {"CH", "German"},
        {"CL", "Spanish"},   {"CN", "Chinese"},    {"CO", "Spanish"},   {"CU", "Spanish"},
        {"CZ", "Czech"},     {"DE", "German"},     {"DK", "Danish"},    {"DZ", "Arabic"},
        {"EG", "Arabic"},    {"ES", "Spanish"},    {"FI", "Finnish"},   {"FR", "French"},
        {"GR", "Greek"},     {"HR", "Croatian"},   {"HU", "Hungarian"}, {"ID", "Indonesian"},
        {"IL", "Hebrew"},    {"IN", "Hindi"},      {"IR", "Persian"},   {"IT", "Italian"},
        {"JP", "Japanese"},  {"KR", "Korean"},     {"MA", "Arabic"},    {"MX", "Spanish"},
        {"NL", "Dutch"},     {"PE", "Spanish"},    {"PL", "Polish"},    {"PT", "Portuguese"},
        {"RO", "Romanian"},  {"RS", "Serbian"},    {"RU", "Russian"},   {"SA", "Arabic"},
        {"SE", "Swedish"},   {"TH", "Thai"},       {"TR", "Turkish"},   {"TW", "Chinese"},
        {"UA", "Ukrainian"}, {"UY", "Spanish"},    {"VE", "Spanish"},   {"VN", "Vietnamese"}};
    const auto it = languages.find(cc);
    return it == languages.end() ? "" : it->second;
}
}  // namespace ox::online::explore
