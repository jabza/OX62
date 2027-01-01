#include "lists.hpp"

#include <algorithm>
#include <map>
#include <set>

#include "common/bands.hpp"

namespace ox::scanner {
namespace {
constexpr int64_t birdie_reach = 1000;

Group group(const std::string& mode) {
    return group_of(mode_from(mode).value_or(Mode::usb));
}

// How far apart the stations are, as far as they keep to anything.
int64_t step_for(const std::string& mode, int64_t hz, int region) {
    switch (group(mode)) {
        case Group::morse:
            return 500;
        case Group::am:
            return hz >= 1'800'000 ? 5000 : region == 2 ? 10'000 : 9000;
        case Group::fm:
            return 10'000;
        case Group::fm_radio:
            return 100'000;
        case Group::voice:
        case Group::digital:
            break;
    }
    return 3000;
}

// Stations on AM and FM keep to whole steps. The others are anywhere.
bool whole_steps(const std::string& mode) {
    const Group g = group(mode);
    return g == Group::am || g == Group::fm || g == Group::fm_radio;
}

std::string title_of(const Part& part, int region) {
    const std::string band = band_title(part.from_hz, region);
    switch (part.use) {
        case Use::cw:
        case Use::beacon:
            return band + " Morse";
        case Use::digital:
            return band + " digital";
        case Use::phone:
            return band + " voice";
        case Use::fm_radio:
            return "FM radio";
        case Use::airband:
            return "airband";
        case Use::above:
            return band;
        case Use::broadcast:
            break;
    }
    return band == "Long wave" ? "long wave" : band == "Medium wave" ? "medium wave" : band + " broadcast";
}

void fill(List& list, const std::string& mode, int region) {
    list.step_hz = step_for(mode, list.from_hz, region);
    while ((list.to_hz - list.from_hz) / list.step_hz >= static_cast<int64_t>(longest_list))
        list.step_hz *= 2;
    int64_t hz = list.from_hz;
    if (whole_steps(mode)) hz = (hz + list.step_hz - 1) / list.step_hz * list.step_hz;
    // LSB is heard below the dial, so its first is a step up and its last on the edge.
    const bool below = mode == "lsb" || mode == "lsb-d";
    if (below) hz += list.step_hz;
    for (const int64_t last = below ? list.to_hz : list.to_hz - 1; hz <= last; hz += list.step_hz)
        if (list.places.size() < longest_list) list.places.push_back({hz, mode, "", 0});
}
}  // namespace

List memories(const json& all, const std::function<bool(int64_t)>& receives) {
    List list;
    list.title = "memories";
    if (!all.is_array()) return list;
    for (const json& m : all) {
        const int64_t hz = m.value("hz", int64_t{0});
        const std::string mode = m.value("mode", "");
        if (!receives(hz) || !mode_from(mode) || list.places.size() >= longest_list) continue;
        list.places.push_back({hz, mode, m.value("name", ""), 0});
    }
    return list;
}

List this_band(int64_t hz, const std::string& mode, int region) {
    List list;
    std::string heard_in = mode;
    const Part* part = part_at(hz, region);
    if (part && part->use == Use::beacon) {
        // Only the international beacons are there, one second of every ten. Above them it's for everybody.
        if (const Part* above = part_at(part->to_hz, region)) {
            part = above;
            heard_in = mode_name(usual_mode(*part));
        }
    }
    const Band* band = band_at(hz, region);
    // Where only a WR12 hears, one part goes on for hundreds of megahertz. A band in it is what people mean.
    if (part && part->use == Use::above) part = nullptr;
    if (part) {
        list.title = title_of(*part, region);
        list.from_hz = part->from_hz;
        list.to_hz = part->to_hz;
    } else if (band) {
        list.title = band_title(hz, region);
        list.from_hz = band->from_hz;
        list.to_hz = band->to_hz;
    } else {
        return list;
    }
    fill(list, heard_in, region);
    return list;
}

bool on_airband(int64_t hz) {
    return hz >= 108'000'000 && hz <= 137'000'000;
}

List airband() {
    List list{"airband", 118'000'000, 136'975'000, 25'000, {}};
    for (int64_t hz = list.from_hz; hz <= list.to_hz; hz += list.step_hz)
        list.places.push_back({hz, "am", "", 0});
    return list;
}

List hf_aircraft(const json& answer) {
    static const std::map<std::string, std::string> areas{{"europe", "Europe"},     {"africa", "Africa"},
                                                          {"americas", "Americas"}, {"asia", "Asia"},
                                                          {"airlines", "airlines"}, {"all", "everywhere"}};
    List list;
    list.title = "HF aircraft";
    if (!answer.is_object()) return list;
    if (const auto area = areas.find(answer.value("area", "")); area != areas.end())
        list.title += ", " + area->second;
    std::set<int64_t> all;
    for (const json& family : answer.value("families", json::array()))
        for (const json& f : family.value("freqs", json::array())) all.insert(f.value("hz", int64_t{0}));
    for (const int64_t hz : all)
        if (hz > 0 && list.places.size() < longest_list) list.places.push_back({hz, "usb", "", 0});
    return list;
}

List cb(const json& plan, const std::string& mode) {
    List list;
    list.title = "CB";
    if (!plan.is_object()) return list;
    if (const std::string name = plan.value("name", ""); !name.empty()) list.title += ", " + name;
    for (const json& c : plan.value("channels", json::array())) {
        const json modes = c.value("modes", json::array());
        const bool allowed = std::any_of(modes.begin(), modes.end(), [&](const json& m) {
            return m.is_string() && m.get_ref<const std::string&>() == mode;
        });
        const int n = c.value("n", 0);
        list.places.push_back({c.value("hz", int64_t{0}), allowed ? mode : c.value("mode", "fm"),
                               "CB " + std::to_string(n), n});
    }
    return list;
}

void leave_out(List& list, const std::vector<int64_t>& birdies) {
    std::erase_if(list.places, [&](const Place& p) {
        const auto b = std::lower_bound(birdies.begin(), birdies.end(), p.hz - birdie_reach);
        return b != birdies.end() && *b <= p.hz + birdie_reach;
    });
}

std::string quiet_group(const Place& place, int region) {
    const Band* band = band_at(place.hz, region);
    return (band ? band->key() : std::to_string(place.hz / 1'000'000)) + " " + group_name(group(place.mode));
}
}  // namespace ox::scanner
