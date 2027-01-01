// Plans and ham bands from OpenX6X00 (LGPL 2.1 or later): src/band_plan.c, src/cfg/ham_bands.c,
// src/broadcasts.c.
#include "bands.hpp"

#include <algorithm>
#include <array>

namespace ox {
namespace {
struct ModeInfo {
    const char* name;
    Group group;
};
constexpr std::array<ModeInfo, 10> modes{{
    {"lsb", Group::voice},
    {"usb", Group::voice},
    {"lsb-d", Group::digital},
    {"usb-d", Group::digital},
    {"cw", Group::morse},
    {"cw-r", Group::morse},
    {"am", Group::am},
    {"sam", Group::am},
    {"fm", Group::fm},
    {"wfm", Group::fm_radio},
}};

constexpr Range ham[] = {{135700, 137800},     {472000, 479000},     {1800000, 2000000},
                         {3500000, 4000000},   {5167000, 5168000},   {5250000, 5450000},
                         {7000000, 7300000},   {10100000, 10150000}, {14000000, 14350000},
                         {18068000, 18168000}, {21000000, 21450000}, {24890000, 24990000},
                         {28000000, 29700000}, {40000000, 45000000}, {50000000, 54000000}};

// IARU Region 1, HF from 16 October 2020, and its VHF plan
constexpr Part region_1[] = {{1810000, 1838000, Use::cw},        {1838000, 1843000, Use::digital},
                             {1843000, 2000000, Use::phone},     {3500000, 3570000, Use::cw},
                             {3570000, 3600000, Use::digital},   {3600000, 3800000, Use::phone},
                             {5351500, 5354000, Use::cw},        {5354000, 5366000, Use::phone},
                             {5366000, 5366500, Use::digital},   {7000000, 7040000, Use::cw},
                             {7040000, 7050000, Use::digital},   {7050000, 7200000, Use::phone},
                             {10100000, 10130000, Use::cw},      {10130000, 10150000, Use::digital},
                             {14000000, 14070000, Use::cw},      {14070000, 14099000, Use::digital},
                             {14099000, 14101000, Use::beacon},  {14101000, 14112000, Use::digital},
                             {14112000, 14350000, Use::phone},   {18068000, 18095000, Use::cw},
                             {18095000, 18109000, Use::digital}, {18109000, 18111000, Use::beacon},
                             {18111000, 18120000, Use::digital}, {18120000, 18168000, Use::phone},
                             {21000000, 21070000, Use::cw},      {21070000, 21120000, Use::digital},
                             {21120000, 21149000, Use::cw},      {21149000, 21151000, Use::beacon},
                             {21151000, 21450000, Use::phone},   {24890000, 24915000, Use::cw},
                             {24915000, 24929000, Use::digital}, {24929000, 24931000, Use::beacon},
                             {24931000, 24990000, Use::phone},   {28000000, 28070000, Use::cw},
                             {28070000, 28190000, Use::digital}, {28190000, 28225000, Use::beacon},
                             {28225000, 29700000, Use::phone},   {50000000, 50100000, Use::cw},
                             {50100000, 50300000, Use::phone},   {50300000, 50400000, Use::digital},
                             {50400000, 50500000, Use::beacon},  {50500000, 52000000, Use::phone}};

// IARU Region 2, September 2020
constexpr Part region_2[] = {{1800000, 1810000, Use::digital},   {1810000, 1839000, Use::cw},
                             {1839000, 1840000, Use::digital},   {1840000, 2000000, Use::phone},
                             {3500000, 3570000, Use::cw},        {3570000, 3600000, Use::digital},
                             {3600000, 4000000, Use::phone},     {5351500, 5354000, Use::cw},
                             {5354000, 5366000, Use::phone},     {5366000, 5366500, Use::digital},
                             {7000000, 7040000, Use::cw},        {7040000, 7050000, Use::digital},
                             {7050000, 7300000, Use::phone},     {10100000, 10130000, Use::cw},
                             {10130000, 10150000, Use::digital}, {14000000, 14070000, Use::cw},
                             {14070000, 14099000, Use::digital}, {14099000, 14101000, Use::beacon},
                             {14101000, 14112000, Use::digital}, {14112000, 14350000, Use::phone},
                             {18068000, 18095000, Use::cw},      {18095000, 18109000, Use::digital},
                             {18109000, 18111000, Use::beacon},  {18111000, 18120000, Use::digital},
                             {18120000, 18168000, Use::phone},   {21000000, 21070000, Use::cw},
                             {21070000, 21120000, Use::digital}, {21120000, 21149000, Use::cw},
                             {21149000, 21151000, Use::beacon},  {21151000, 21450000, Use::phone},
                             {24890000, 24915000, Use::cw},      {24915000, 24929000, Use::digital},
                             {24929000, 24931000, Use::beacon},  {24931000, 24990000, Use::phone},
                             {28000000, 28070000, Use::cw},      {28070000, 28190000, Use::digital},
                             {28190000, 28225000, Use::beacon},  {28225000, 29700000, Use::phone},
                             {50000000, 50100000, Use::cw},      {50100000, 50400000, Use::phone},
                             {50400000, 50500000, Use::beacon},  {50500000, 54000000, Use::phone}};

// IARU Region 3, R3-004 Rev. 2, November 2024
constexpr Part region_3[] = {{1800000, 1830000, Use::cw},       {1830000, 1840000, Use::digital},
                             {1840000, 2000000, Use::phone},    {3500000, 3535000, Use::cw},
                             {3535000, 3900000, Use::phone},    {5351500, 5354000, Use::cw},
                             {5354000, 5366000, Use::phone},    {5366000, 5366500, Use::digital},
                             {7000000, 7030000, Use::cw},       {7030000, 7200000, Use::phone},
                             {10100000, 10130000, Use::cw},     {10130000, 10150000, Use::digital},
                             {14000000, 14070000, Use::cw},     {14070000, 14099500, Use::digital},
                             {14099500, 14100500, Use::beacon}, {14100500, 14350000, Use::phone},
                             {18068000, 18095000, Use::cw},     {18095000, 18109500, Use::digital},
                             {18109500, 18110500, Use::beacon}, {18110500, 18168000, Use::phone},
                             {21000000, 21070000, Use::cw},     {21070000, 21149500, Use::digital},
                             {21149500, 21150500, Use::beacon}, {21150500, 21450000, Use::phone},
                             {24890000, 24915000, Use::cw},     {24915000, 24929500, Use::digital},
                             {24929500, 24930500, Use::beacon}, {24930500, 24990000, Use::phone},
                             {28000000, 28070000, Use::cw},     {28070000, 28190000, Use::digital},
                             {28190000, 28225000, Use::beacon}, {28225000, 29700000, Use::phone},
                             {50000000, 50100000, Use::cw},     {50100000, 54000000, Use::phone}};

constexpr Part others[] = {{148500, 283500, Use::broadcast},     {525000, 1705000, Use::broadcast},
                           {2300000, 2495000, Use::broadcast},   {3200000, 3400000, Use::broadcast},
                           {3900000, 4000000, Use::broadcast},   {4750000, 5060000, Use::broadcast},
                           {5900000, 6200000, Use::broadcast},   {7200000, 7450000, Use::broadcast},
                           {9400000, 9900000, Use::broadcast},   {11600000, 12100000, Use::broadcast},
                           {13570000, 13870000, Use::broadcast}, {15100000, 15830000, Use::broadcast},
                           {17480000, 17900000, Use::broadcast}, {18900000, 19020000, Use::broadcast},
                           {21450000, 21850000, Use::broadcast}, {25670000, 26100000, Use::broadcast},
                           {55000001, 87500000, Use::above},     {87500000, 108000000, Use::fm_radio},
                           {108000000, 137000001, Use::airband}, {137000001, 1000000001, Use::above}};

Band ham_band(const char* name, int64_t from, int64_t to, bool button, int64_t start, Mode mode) {
    return {name, from, to, Use::phone, button, button, start, mode};
}
Band broadcast(const char* name, int64_t from, int64_t to) {
    return {name, from, to, Use::broadcast, false, true, from, Mode::am};
}

// The first dials are the voice meeting points of the IARU's plans, as in OpenX6X00.
std::vector<Band> make_bands(int region) {
    const bool americas = region == 2;
    std::vector<Band> all{
        ham_band("2200m", 135700, 137801, false, 136000, Mode::cw),
        broadcast("long_wave", 148500, 283500),
        ham_band("630m", 472000, 479001, false, 472500, Mode::cw),
        broadcast("medium_wave", 525000, 1705000),
        ham_band("160m", 1800000, 2000001, true, 1910000, Mode::lsb),
        broadcast("120m", 2300000, 2495000),
        broadcast("90m", 3200000, 3400000),
        ham_band("80m", 3500000, americas ? 4000001 : 3900000, true, 3690000, Mode::lsb),
    };
    // Only where hams don't have it.
    if (!americas) all.push_back(broadcast("75m", 3900000, 4000000));
    all.insert(all.end(),
               {
                   broadcast("60m", 4750000, 5060000),
                   ham_band("60m", 5250000, 5450001, false, 5351500, Mode::usb),
                   broadcast("49m", 5900000, 6200000),
                   ham_band("40m", 7000000, americas ? 7300001 : 7200000, true, 7090000, Mode::lsb),
                   broadcast("41m", americas ? 7300001 : 7200000, 7450000),
                   broadcast("31m", 9400000, 9900000),
                   ham_band("30m", 10100000, 10150001, true, 10116000, Mode::cw),
                   broadcast("25m", 11600000, 12100000),
                   broadcast("22m", 13570000, 13870000),
                   ham_band("20m", 14000000, 14350001, true, 14285000, Mode::usb),
                   broadcast("19m", 15100000, 15830000),
                   broadcast("16m", 17480000, 17900000),
                   ham_band("17m", 18068000, 18168001, true, 18130000, Mode::usb),
                   broadcast("15m", 18900000, 19020000),
                   ham_band("15m", 21000000, 21450000, true, 21285000, Mode::usb),
                   broadcast("13m", 21450000, 21850000),
                   ham_band("12m", 24890000, 24990001, true, 24950000, Mode::usb),
                   broadcast("11m", 25670000, 26100000),
                   ham_band("10m", 28000000, 29700001, true, 28360000, Mode::usb),
                   ham_band("8m", 40000000, 45000001, false, 40680000, Mode::usb),
                   ham_band("6m", 50000000, 54000001, true, 50150000, Mode::usb),
                   {"fm", 87500000, 108000000, Use::fm_radio, true, true, 88000000, Mode::wfm},
                   {"airband", 108000000, 137000001, Use::airband, true, true, 118000000, Mode::am},
               });
    // Long wave isn't on stock's BAND buttons, on neither of its two settings.
    all[1].all_button = false;
    return all;
}

// Where hams have them, and their usual frequency for FM. Wider than in some countries, as it is only for
// listening.
std::vector<Band> make_wr12_bands(int region) {
    if (region == 2)
        return {ham_band("2m", 144000000, 148000001, true, 146520000, Mode::fm),
                ham_band("1.25m", 222000000, 225000001, true, 223500000, Mode::fm),
                ham_band("70cm", 420000000, 450000001, true, 446000000, Mode::fm),
                ham_band("33cm", 902000000, 928000001, true, 927500000, Mode::fm)};
    if (region == 3)
        return {ham_band("2m", 144000000, 148000001, true, 145000000, Mode::fm),
                ham_band("70cm", 430000000, 440000001, true, 433000000, Mode::fm)};
    return {ham_band("4m", 70000000, 70500001, true, 70450000, Mode::fm),
            ham_band("2m", 144000000, 146000001, true, 145500000, Mode::fm),
            ham_band("70cm", 430000000, 440000001, true, 433500000, Mode::fm)};
}

template <class List>
auto find(const List& list, int64_t hz) {
    for (const auto& x : list)
        if (hz >= x.from_hz && hz < x.to_hz) return &x;
    return static_cast<decltype(&*std::begin(list))>(nullptr);
}
}  // namespace

const char* mode_name(Mode m) {
    return modes[static_cast<size_t>(m)].name;
}
std::optional<Mode> mode_from(const std::string& name) {
    for (size_t i = 0; i < modes.size(); ++i)
        if (name == modes[i].name) return static_cast<Mode>(i);
    return {};
}
Group group_of(Mode m) {
    return modes[static_cast<size_t>(m)].group;
}
const char* group_name(Group g) {
    constexpr std::array names{"voice", "morse", "digital", "am", "fm", "fm_radio"};
    return names[static_cast<size_t>(g)];
}
const char* use_name(Use u) {
    constexpr std::array names{"cw", "dig", "phone", "beacon", "broadcast", "fm", "airband", ""};
    return names[static_cast<size_t>(u)];
}

std::span<const Part> ham_plan(int region) {
    if (region == 2) return region_2;
    if (region == 3) return region_3;
    return region_1;
}

const Part* part_at(int64_t hz, int region) {
    if (const Part* p = find(ham_plan(region), hz)) return p;
    return find(others, hz);
}

Mode usual_mode(const Part& p) {
    switch (p.use) {
        case Use::cw:
        case Use::beacon:
            return Mode::cw;
        case Use::broadcast:
        case Use::airband:
            return Mode::am;
        case Use::fm_radio:
            return Mode::wfm;
        case Use::above:
            return Mode::fm;
        case Use::digital:
        case Use::phone:
            break;
    }
    // Hams use LSB below 10 MHz and USB above by custom. 60m is the exception: USB by rule where it's
    // allowed.
    const bool sixty = p.from_hz >= 5000000 && p.from_hz < 6000000;
    return p.from_hz < 10000000 && !sixty ? Mode::lsb : Mode::usb;
}

std::span<const Range> ham_ranges() {
    return ham;
}
bool in_ham_band(int64_t hz) {
    for (const Range& r : ham)
        if (hz >= r.from_hz && hz <= r.to_hz) return true;
    return false;
}

const std::vector<Band>& bands(int region) {
    static const std::array<std::vector<Band>, 3> all{make_bands(1), make_bands(2), make_bands(3)};
    return all[region == 2 ? 1 : region == 3 ? 2 : 0];
}
const std::vector<Band>& wr12_bands(int region) {
    static const std::array<std::vector<Band>, 3> all{make_wr12_bands(1), make_wr12_bands(2),
                                                      make_wr12_bands(3)};
    return all[region == 2 ? 1 : region == 3 ? 2 : 0];
}
const Band* band_at(int64_t hz, int region) {
    const Band* b = find(bands(region), hz);
    return b ? b : find(wr12_bands(region), hz);
}

std::string band_title(int64_t hz, int region) {
    const Band* band = band_at(hz, region);
    if (!band) return "";
    if (band->kind == Use::fm_radio) return "FM";
    std::string title = band->name;
    std::replace(title.begin(), title.end(), '_', ' ');
    if (title[0] >= 'a') title[0] = static_cast<char>(title[0] - 'a' + 'A');
    return title;
}

std::optional<Mode> UsualMode::tuned(int64_t hz, int region) {
    const Part* p = part_at(hz, region);
    if (!p || p == last_) return {};
    last_ = p;
    return usual_mode(*p);
}
}  // namespace ox
