#include "app_here.hpp"

#include <algorithm>
#include <cstdlib>

#include "../display.hpp"
#include "../words.hpp"
#include "common/bands.hpp"

namespace ox {
const json station_kinds = {"cb", "volmet", "utility", "special", "aircraft", "local", "broadcast"};

namespace {
std::string small_letters(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return text;
}

// "JS8 calling" is in the app's mode "js8".
std::string mode_of(const json& spot) {
    const std::string name = small_letters(field(spot, "name", ""));
    return name.substr(0, name.find(' '));
}

AppPlace by_station(const json& station) {
    const std::string kind = field(station, "kind", "");
    if (kind == "cb") return {"cb", field(station, "name", "")};
    if (kind == "volmet") return {"weather", "volmet"};
    if (kind == "aircraft") return {"broadcasts", "aircraft"};
    if (kind == "local") return {"broadcasts", "local"};
    if (kind == "broadcast") return {"broadcasts", "global"};
    if (kind != "utility" && kind != "special") return {};
    const std::string said = small_letters(field(station, "name", "") + " " + field(station, "detail", ""));
    if (said.find("navtex") != said.npos) return {"weather", "navtex"};
    for (const char* word : {"weather", "chart", "fax", "meteo"})
        if (said.find(word) != said.npos) return {"weather", "charts"};
    return {"broadcasts", "special"};
}
}  // namespace

AppPlace app_here(int64_t hz, const std::string& mode, int region, const json& station, const json& spots) {
    const AppPlace known = by_station(station);
    if (known.app == "cb") return known;

    const json* nearest = nullptr;
    const auto away = [hz](const json& spot) { return std::llabs(field(spot, "hz", int64_t(0)) - hz); };
    if (spots.is_array())
        for (const json& spot : spots)
            if (!nearest || away(spot) < away(*nearest)) nearest = &spot;
    if (nearest) return {"digital", mode_of(*nearest)};

    // The three frequencies of NavTex are the same all over the world.
    for (const int64_t navtex : {490'000, 518'000, 4'209'500})
        if (std::llabs(hz - navtex) <= 1000) return {"weather", "navtex"};

    const Part* part = part_at(hz, region);
    const auto is = [part](Use use) { return part && part->use == use; };
    // Talking on a ham band: a contact to write down. Broadcasters are in some of them too, but on AM.
    const AppPlace contact = {"logbook", "new"};
    const bool ham = is(Use::phone) || is(Use::digital) || is(Use::beacon);
    if (ham && (mode == "usb" || mode == "lsb" || mode == "fm")) return contact;
    if (!known.app.empty()) return known;
    if (is(Use::broadcast) || is(Use::fm_radio)) return {"broadcasts", "local"};
    if (is(Use::airband)) return {"flights", ""};
    if (mode.starts_with("cw") || is(Use::cw)) return {"morse", "chat"};
    if (ham && mode == "am") return contact;
    return {};
}

namespace {
void open_it(Display& display, const AppPlace& there) {
    if (there.app.empty() || !display.open_app(there.app, there.at))
        display.say(tr("No app for this frequency. Press APP for all of them."), MessageLook::Kind::info);
}
}  // namespace

// Stations knows most of it. Without an answer from it the band and the mode have to do.
void open_app_here(Display& display) {
    const auto& radio = display.known.radio;
    const auto hz = radio.get("hz", int64_t(0));
    const std::string mode = radio.get("mode", "");
    const int64_t low = radio.get("low_hz", int64_t(0)), high = radio.get("high_hz", int64_t(3000));
    const bool under = mode.starts_with("lsb");
    const json inside = {{"from", std::min(hz + (under ? -high : low), hz - 100)},
                         {"to", std::max(hz + (under ? -low : high), hz + 100)},
                         {"kinds", json::array({"digital"})},
                         {"max", 20}};
    display.services.look(
        "Stations", "name", {{"hz", hz}, {"kinds", station_kinds}},
        [&display, hz, mode, inside, front = &display.front()](const json& station) {
            display.services.look(
                "Stations", "names", inside, [&display, hz, mode, station, front](const json& spots) {
                    if (&display.front() != front) return;  // you've gone somewhere else since
                    open_it(display, app_here(hz, mode, display.known.region(), station, spots));
                });
        });
}
}  // namespace ox
