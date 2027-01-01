#include "read.hpp"

#include <cmath>

#include "../hostile.hpp"
#include "common/references.hpp"
#include "note.hpp"

namespace ox::online::activity {
namespace {
constexpr size_t most_looked_at = 5000;
constexpr size_t call_letters = 13;  // one more than a callsign has: cut off, a longer one would be another's
constexpr double highest_hz = 1e10;

// The report's callsign, frequency and band, when they make sense.
bool begin(Report& r, const json& from, const char* call, double hz, const Where& where) {
    r.call = text_of(from, call, call_letters);
    if (!is_callsign(r.call) || !(hz > 0 && hz < highest_hz)) return false;
    r.hz = std::llround(hz);
    r.band = where.band(r.hz);
    return !r.band.empty();
}

std::string caller(const json& from, const char* field) {
    const std::string by = text_of(from, field, call_letters + 3);
    // Skimmers add "-#" to their name.
    const std::string call = by.substr(0, by.find('-'));
    return is_callsign(call) ? call : "";
}

// The programme's own word first, as two of them number in the same way.
std::string kind_of(const std::string& programme, const std::string& reference) {
    static constexpr std::pair<const char*, const char*> programmes[] = {
        {"SOTA", "hill"},     {"GMA", "hill"},     {"POTA", "park"},       {"WWFF", "nature"},
        {"WWBOTA", "bunker"}, {"HOTA", "history"}, {"LLOTA", "lake"},      {"TOTA", "tower"},
        {"WCA", "castle"},    {"MOTA", "mill"},    {"ARLHS", "lighthouse"}};
    for (const auto& [name, kind] : programmes)
        if (programme == name) return kind;
    const std::string kind = kind_of_place(reference);
    return kind == "island" ? "" : kind;
}

void take_reference(Report& r, const json& ref) {
    const std::string reference = text_of(ref, "id", 16);
    const std::string kind = kind_of(text_of(ref, "activity", 10), reference);
    if (reference.empty() || kind.empty()) return;
    r.kind = kind;
    r.reference = reference;
    r.place = text_of(ref, "name", 60);
    const auto lat = number_of(ref, "latitude"), lon = number_of(ref, "longitude");
    if (lat && lon && std::abs(*lat) <= 90 && std::abs(*lon) <= 180) r.at = Position{*lat, *lon};
}
}  // namespace

std::optional<std::vector<Report>> read_hamqth(std::string_view body, const Where& where) {
    const std::optional<json> all = read_json(body);
    if (!all || !all->is_object() || !all->contains("spots") || !(*all)["spots"].is_array()) return {};
    std::vector<Report> out;
    size_t looked_at = 0;
    for (const json& s : (*all)["spots"]) {
        if (++looked_at > most_looked_at) break;
        Report r;
        const auto when = utc_of(text_of(s, "time", 30));
        if (!when || !begin(r, s, "dxcall", number_of(s, "freq").value_or(0) * 1000, where)) continue;
        r.when = *when;
        r.note = text_of(s, "comment", 80);
        r.mode = mode_of(text_of(s, "mode", 10), r.note, r.hz, where.region);
        r.by = caller(s, "spotter");
        r.by_continent = where.by_continent;
        r.over = says_over(r.note);
        const Reference found = reference_in(r.note);
        r.kind = found.kind;
        r.reference = found.reference;
        out.push_back(std::move(r));
    }
    return out;
}

std::optional<std::vector<Report>> read_spothole(std::string_view body, const Where& where) {
    const std::optional<json> all = read_json(body);
    if (!all || !all->is_array()) return {};
    std::vector<Report> out;
    size_t looked_at = 0;
    for (const json& s : *all) {
        if (++looked_at > most_looked_at) break;
        Report r;
        const auto when = number_of(s, "time");
        if (!when || !begin(r, s, "dx_call", number_of(s, "freq").value_or(0), where)) continue;
        for (const json& ref : list_of(s, "activity_refs"))
            if (r.reference.empty()) take_reference(r, ref);
        if (r.reference.empty()) continue;
        r.when = *when;
        r.note = text_of(s, "comment", 80);
        std::string said = text_of(s, "mode", 10);
        if (said.empty()) said = text_of(s, "mode_type", 10);
        r.mode = mode_of(said, r.note, r.hz, where.region);
        r.by = caller(s, "de_call");
        r.by_continent = text_of(s, "de_continent", 2);
        r.over = is_true(s, "qrt") || says_over(r.note);
        out.push_back(std::move(r));
    }
    return out;
}

std::optional<std::vector<Skimmed>> read_rbn(std::string_view body, const BandOf& band, double now) {
    const std::optional<json> all = read_json(body);
    if (!all || !all->is_object() || !all->contains("spots") || !(*all)["spots"].is_array()) return {};
    std::vector<Skimmed> out;
    for (const json& s : (*all)["spots"]) {
        if (out.size() == most_looked_at) break;
        const double hz = number_of(s, "freq").value_or(0) * 1000, age = number_of(s, "age").value_or(-1);
        Skimmed heard{text_of(s, "dxcall", call_letters), "", now - age};
        if (!is_callsign(heard.call) || !(hz > 0 && hz < highest_hz) || age < 0 || age > 3600) continue;
        heard.band = band(std::llround(hz));
        if (!heard.band.empty()) out.push_back(std::move(heard));
    }
    return out;
}
}  // namespace ox::online::activity
