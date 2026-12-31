#include "spots.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>

#include "common/bands.hpp"
#include "number.hpp"

namespace ox::stations {
namespace {
using json = nlohmann::json;
constexpr time_t hour_s = 3600;

// Plain letters only, and no longer than that.
std::string clean(const json& report, const char* field, size_t longest) {
    const auto it = report.find(field);
    if (it == report.end() || !it->is_string()) return "";
    std::string out;
    for (char c : it->get_ref<const std::string&>()) {
        if (out.size() == longest) break;
        if (c >= ' ' && c <= '~') out += c;
    }
    return out;
}

int64_t number(const json& report, const char* field) {
    const auto it = report.find(field);
    return it != report.end() && it->is_number_integer() ? whole(*it) : 0;
}

bool is_callsign(const std::string& call) {
    bool digit = false, letter = false;
    for (char c : call) {
        const bool d = c >= '0' && c <= '9', l = c >= 'A' && c <= 'Z';
        if (!d && !l && c != '/') return false;
        digit |= d;
        letter |= l;
    }
    return digit && letter && call.size() >= 3 && call.size() <= 12;
}

bool same_station(const Spot& a, const Spot& b) {
    return a.call == b.call && std::abs(a.hz - b.hz) <= 1000;
}

json spot_json(const Spot& s) {
    return {
        {"call", s.call},   {"hz", s.hz},     {"mode", s.mode}, {"kind", s.kind}, {"reference", s.reference},
        {"place", s.place}, {"note", s.note}, {"by", s.by},     {"time", s.time}};
}
}  // namespace

void add_spots(std::vector<Spot>& to, const json& reports, time_t now) {
    constexpr std::array modes{"cw", "lsb", "usb", "am", "fm", "digital"};
    if (!reports.is_array()) return;
    size_t looked_at = 0;
    for (const json& r : reports) {
        if (++looked_at > most_spots) break;
        if (!r.is_object()) continue;
        // One letter more than a callsign has: cut off, a longer one would be somebody else's.
        Spot s{clean(r, "call", 13), number(r, "hz"),           clean(r, "mode", 8),
               clean(r, "kind", 12), clean(r, "reference", 16), clean(r, "place", 60),
               clean(r, "note", 80), clean(r, "by", 12),        number(r, "time")};
        if (!is_callsign(s.call) || s.hz < 100'000 || s.hz > 60'000'000 || s.time > now + 60 ||
            s.time <= now - hour_s || std::find(modes.begin(), modes.end(), s.mode) == modes.end())
            continue;
        const auto old =
            std::find_if(to.begin(), to.end(), [&](const Spot& x) { return same_station(x, s); });
        const bool over = r.contains("over") && r["over"] == true;
        if (old == to.end()) {
            if (!over) to.push_back(std::move(s));
        } else if (s.time >= old->time) {
            if (over) {
                to.erase(old);
                continue;
            }
            // A hill or a park isn't lost because a later report doesn't mention it.
            if (s.reference.empty()) s.kind = old->kind, s.reference = old->reference, s.place = old->place;
            *old = std::move(s);
        }
    }
    std::stable_sort(to.begin(), to.end(), [](const Spot& a, const Spot& b) { return a.time > b.time; });
    if (to.size() > most_spots) to.resize(most_spots);
}

bool drop_old_spots(std::vector<Spot>& spots, time_t now) {
    return std::erase_if(spots, [&](const Spot& s) { return s.time <= now - hour_s; }) > 0;
}

json spot_list(const json& args, const std::vector<Spot>& spots, int region) {
    const std::string band = args.value("band", ""), kind = args.value("kind", "");
    const size_t max = count(args, "max", 100, most_spots);
    json out = json::array();
    for (const Spot& s : spots) {
        const Band* b = band_at(s.hz, region);
        const std::string on = b ? b->name : "";
        if (out.size() == max || (!band.empty() && on != band) || (!kind.empty() && s.kind != kind)) continue;
        out.push_back(spot_json(s));
        out.back()["band"] = on;
    }
    return out;
}
}  // namespace ox::stations
