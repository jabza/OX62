#pragma once
// Where the bands and their parts are, the usual mode of each, and the ham bands you may send on. Compiled in
// on purpose: what may transmit must never come from a file that can be replaced.
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ox {
enum class Mode { lsb, usb, lsb_d, usb_d, cw, cw_r, am, sam, fm, wfm };
const char* mode_name(Mode m);  // "usb-d", as everywhere in OX62
std::optional<Mode> mode_from(const std::string& name);

// The modes that share a filter, a tuning step and an AGC speed.
enum class Group { voice, morse, digital, am, fm, fm_radio };
Group group_of(Mode m);
const char* group_name(Group g);  // "fm_radio", as in the names of the settings

enum class Use { cw, digital, phone, beacon, broadcast, fm_radio, airband, above };
const char* use_name(Use u);  // "cw", "dig", "phone", "beacon", "broadcast", "fm", "airband", ""

struct Part {
    int64_t from_hz, to_hz;  // ends just before to_hz, so neighbours never overlap
    Use use;
};

// region is the ITU region, 1 to 3 (geo.hpp). The ham plan counts first: 3.9 to 4 and 7.2 to 7.3 MHz are ham
// in the Americas and broadcasting elsewhere.
std::span<const Part> ham_plan(int region);
const Part* part_at(int64_t hz, int region);
Mode usual_mode(const Part& part);

// "TX allowed: Ham bands". A worldwide list, wider than some countries allow; both edges belong to it.
struct Range {
    int64_t from_hz, to_hz;
    bool operator==(const Range&) const = default;
};
std::span<const Range> ham_ranges();
bool in_ham_band(int64_t hz);

struct Band {
    std::string name;  // "20m", "medium_wave", "long_wave", "fm" or "airband"
    int64_t from_hz, to_hz;
    Use kind;          // phone for a ham band, else broadcast, fm_radio or airband
    bool ham_button;   // the BAND buttons stop here on HAM BAND
    bool all_button;   // and on ALL BAND
    int64_t start_hz;  // where it begins the first time
    Mode start_mode;
    // Two bands are called 15m and two 60m, so this tells them apart.
    std::string key() const { return kind == Use::broadcast ? name + " broadcast" : name; }
};
// Lowest first.
const std::vector<Band>& bands(int region);
// Those it takes a WR12 to hear. None is in ham_ranges(): the radio can't send there.
const std::vector<Band>& wr12_bands(int region);
const Band* band_at(int64_t hz, int region);  // of both
// For the screen: "20m", "Medium wave", "FM", or empty outside every band.
std::string band_title(int64_t hz, int region);

// Picks the usual mode when the dial crosses into another part of a band, and never inside one. Outside every
// part the last one still counts, so leaving a band by accident and coming back keeps the mode picked by
// hand.
class UsualMode {
public:
    std::optional<Mode> tuned(int64_t hz, int region);
    // The dial jumped and brought its own mode: a memory, a band button, a station.
    void moved(int64_t hz, int region) { last_ = part_at(hz, region); }

private:
    const Part* last_ = nullptr;
};
}  // namespace ox
