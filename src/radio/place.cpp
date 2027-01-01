#include "place.hpp"

namespace ox::radio {
namespace {
json to_json(const Spot& s) {
    return {{"hz", s.hz}, {"mode", mode_name(s.mode)}};
}

std::optional<Spot> spot_from(const json& j) {
    const auto hz = j.find("hz"), mode = j.find("mode");
    if (hz == j.end() || mode == j.end() || !hz->is_number_integer() || !mode->is_string()) return {};
    const auto m = mode_from(mode->get<std::string>());
    const auto n = hz->get<int64_t>();
    // Up to what a transverter can show.
    if (!m || n < 100'000 || n > 10'500'000'000) return {};
    return Spot{n, *m};
}

const json& part(const json& j, const char* name) {
    static const json nothing;
    const auto it = j.find(name);
    return it == j.end() ? nothing : *it;
}

int whole(const json& j, const char* name) {
    const json& v = part(j, name);
    return v.is_number_integer() ? v.get<int>() : 0;
}
}  // namespace

bool can_receive(int64_t chip_hz) {
    return (chip_hz >= 100'000 && chip_hz <= 55'000'000) || (chip_hz >= 87'500'000 && chip_hz <= 137'000'000);
}

json to_json(const Place& p) {
    json j{{"vfo", p.vfo ? "B" : "A"}, {"vfos", {{"A", to_json(p.vfos[0])}, {"B", to_json(p.vfos[1])}}}};
    for (const auto& [key, spot] : p.bands) j["bands"][key] = to_json(spot);
    for (const auto& [group, f] : p.filters)
        j["filters"][group_name(group)] = {
            {"preset", f.preset}, {"low_hz", f.by_hand.low_hz}, {"high_hz", f.by_hand.high_hz}};
    for (const auto& [at, network] : p.atu) j["atu"][std::to_string(at)] = network;
    if (p.chip_bands) j["chip_bands"] = *p.chip_bands;
    for (size_t i = 0; i < 2; ++i)
        if (p.without_wr12[i]) j["without_wr12"][i ? "B" : "A"] = to_json(*p.without_wr12[i]);
    for (const auto& [id, is_one] : p.wr12) j["wr12"][id] = is_one;
    if (p.wr12_out) j["wr12_out"] = true;
    return j;
}

Place place_from(const json& j) {
    Place p;
    if (!j.is_object()) return p;
    p.vfo = part(j, "vfo") == "B";
    const json& vfos = part(j, "vfos");
    p.vfos[0] = spot_from(part(vfos, "A")).value_or(p.vfos[0]);
    p.vfos[1] = spot_from(part(vfos, "B")).value_or(p.vfos[1]);
    for (const auto& [key, spot] : part(j, "bands").items())
        if (const auto s = spot_from(spot)) p.bands[key] = *s;
    for (const Group g :
         {Group::voice, Group::morse, Group::digital, Group::am, Group::fm, Group::fm_radio}) {
        const json& f = part(part(j, "filters"), group_name(g));
        const int preset = whole(f, "preset");
        if (f.contains("preset") && preset >= 0 && preset <= 3)
            p.filters[g] = {preset, {whole(f, "low_hz"), whole(f, "high_hz")}};
    }
    for (const auto& [at, network] : part(j, "atu").items())
        if (network.is_number_unsigned() && at.size() < 10 && at.find_first_not_of("0123456789") == at.npos)
            p.atu[std::stoll("0" + at)] = network.get<uint32_t>();
    p.without_wr12 = {spot_from(part(part(j, "without_wr12"), "A")),
                      spot_from(part(part(j, "without_wr12"), "B"))};
    for (const auto& [id, is_one] : part(j, "wr12").items())
        if (is_one.is_boolean()) p.wr12[id] = is_one.get<bool>();
    p.wr12_out = part(j, "wr12_out") == true;
    const json& switches = part(j, "chip_bands");
    if (switches.is_array() && switches.size() == chip::block_bands) {
        chip::BandSwitches on{};
        for (size_t i = 0; i < on.size(); ++i) on[i] = switches[i] == 1;
        p.chip_bands = on;
    }
    return p;
}
}  // namespace ox::radio
