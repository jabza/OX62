#include "log_words.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>

#include "common/bands.hpp"
#include "common/geo.hpp"
#include "list.hpp"

namespace ox {
namespace {
constexpr struct {
    const char* name;
    int64_t from_khz, to_khz;
} log_bands[] = {
    {"2190m", 135, 138},
    {"630m", 472, 479},
    {"560m", 501, 504},
    {"160m", 1800, 2000},
    {"80m", 3500, 4000},
    {"60m", 5060, 5450},
    {"40m", 7000, 7300},
    {"30m", 10100, 10150},
    {"20m", 14000, 14350},
    {"17m", 18068, 18168},
    {"15m", 21000, 21450},
    {"12m", 24890, 24990},
    {"10m", 28000, 29700},
    {"8m", 40000, 45000},
    {"6m", 50000, 54000},
    {"5m", 54001, 69900},
    {"4m", 70000, 71000},
    {"2m", 144000, 148000},
    {"1.25m", 222000, 225000},
    {"70cm", 420000, 450000},
    {"33cm", 902000, 928000},
    {"23cm", 1240000, 1300000},
    {"13cm", 2300000, 2450000},
    {"9cm", 3300000, 3500000},
    {"6cm", 5650000, 5925000},
    {"3cm", 10000000, 10500000},
    {"1.25cm", 24000000, 24250000},
    {"6mm", 47000000, 47200000},
    {"4mm", 75500000, 81000000},
    {"2.5mm", 119980000, 123000000},
    {"2mm", 134000000, 149000000},
    {"1mm", 241000000, 250000000},
    {"submm", 300000000, 7500000000},
};
constexpr int64_t highest_hz = 7'500'000'000'000;

// What a paper log says for a band.
constexpr struct {
    const char *said, *band;
} on_paper[] = {
    {"1.8", "160m"}, {"3.5", "80m"}, {"7", "40m"},  {"10", "30m"}, {"14", "20m"}, {"18", "17m"},
    {"21", "15m"},   {"24", "12m"},  {"28", "10m"}, {"50", "6m"},  {"144", "2m"},
};

// ADIF's modes, https://www.adif.org/318/ADIF_318.htm#Mode_Enumeration, each with what it has as a part of
// it. Olivia's have a rule of their own below.
constexpr struct {
    const char *name, *parts;
} modes[] = {
    {"AM", ""},
    {"ARDOP", ""},
    {"ATV", ""},
    {"CHIP", "CHIP64,CHIP128"},
    {"CLO", ""},
    {"CONTESTI", ""},
    {"CW", "PCW"},
    {"DIGITALVOICE", "C4FM,DMR,DSTAR,FREEDV,M17"},
    {"DOMINO", "DOM-M,DOM4,DOM5,DOM8,DOM11,DOM16,DOM22,DOM44,DOM88,DOMINOEX,DOMINOF"},
    {"DYNAMIC", "FREEDATA,VARA HF,VARA SATELLITE,VARA FM 1200,VARA FM 9600"},
    {"FAX", ""},
    {"FM", ""},
    {"FSK441", ""},
    {"FSK", "SCAMP_FAST,SCAMP_SLOW,SCAMP_VSLOW"},
    {"FT8", ""},
    {"HELL", "FMHELL,FSKH105,FSKH245,FSKHELL,HELL80,HELLX5,HELLX9,HFSK,PSKHELL,SLOWHELL"},
    {"ISCAT", "ISCAT-A,ISCAT-B"},
    {"JT4", "JT4A,JT4B,JT4C,JT4D,JT4E,JT4F,JT4G"},
    {"JT6M", ""},
    {"JT9",
     "JT9-1,JT9-2,JT9-5,JT9-10,JT9-30,JT9A,JT9B,JT9C,JT9D,JT9E,JT9E FAST,JT9F,JT9F FAST,JT9G,JT9G FAST,"
     "JT9H,JT9H FAST"},
    {"JT44", ""},
    {"JT65", "JT65A,JT65B,JT65B2,JT65C,JT65C2"},
    {"MFSK",
     "FSQCALL,FST4,FST4W,FT2,FT4,JS8,JTMS,JTTY,MFSK4,MFSK8,MFSK11,MFSK16,MFSK22,MFSK31,MFSK32,MFSK64,"
     "MFSK64L,MFSK128,MFSK128L,Q65"},
    {"MSK144", ""},
    {"MTONE", "SCAMP_OO,SCAMP_OO_SLW"},
    {"MT63", ""},
    {"OFDM", "RIBBIT_PIX,RIBBIT_SMS"},
    {"OLIVIA", ""},
    {"OPERA", "OPERA-BEACON,OPERA-QSO"},
    {"PAC", "PAC2,PAC3,PAC4"},
    {"PAX", "PAX2"},
    {"PKT", ""},
    {"PSK",
     "8PSK125,8PSK125F,8PSK125FL,8PSK250,8PSK250F,8PSK250FL,8PSK500,8PSK500F,8PSK1000,8PSK1000F,8PSK1200F,"
     "FSK31,PSK10,PSK31,PSK63,PSK63F,PSK63RC4,PSK63RC5,PSK63RC10,PSK63RC20,PSK63RC32,PSK125,PSK125C12,"
     "PSK125R,PSK125RC10,PSK125RC12,PSK125RC16,PSK125RC4,PSK125RC5,PSK250,PSK250C6,PSK250R,PSK250RC2,"
     "PSK250RC3,PSK250RC5,PSK250RC6,PSK250RC7,PSK500,PSK500C2,PSK500C4,PSK500R,PSK500RC2,PSK500RC3,"
     "PSK500RC4,PSK800C2,PSK800RC2,PSK1000,PSK1000C2,PSK1000R,PSK1000RC2,PSKAM10,PSKAM31,PSKAM50,PSKFEC31,"
     "QPSK31,QPSK63,QPSK125,QPSK250,QPSK500,SIM31"},
    {"PSK2K", ""},
    {"Q15", ""},
    {"QRA64", "QRA64A,QRA64B,QRA64C,QRA64D,QRA64E"},
    {"ROS", "ROS-EME,ROS-HF,ROS-MF"},
    {"RTTY", "ASCI"},
    {"RTTYM", ""},
    {"SSB", "LSB,USB"},
    {"SSTV", ""},
    {"T10", ""},
    {"THOR", "THOR-M,THOR4,THOR5,THOR8,THOR11,THOR16,THOR22,THOR25X4,THOR50X1,THOR50X2,THOR100"},
    {"THRB", "THRBX,THRBX1,THRBX2,THRBX4,THROB1,THROB2,THROB4"},
    {"TOR", "AMTORFEC,GTOR,NAVTEX,SITORB"},
    {"V4", ""},
    {"VOI", ""},
    {"WINMOR", ""},
    {"WSPR", ""},
};

constexpr int64_t from_1930 = -1'262'304'000;

bool is_figure(char c) {
    return c >= '0' && c <= '9';
}
bool is_capital(char c) {
    return c >= 'A' && c <= 'Z';
}
bool is_figures(const std::string& text) {
    return std::all_of(text.begin(), text.end(), is_figure);
}

// "14.285", "20m", "7074" for 7.074 MHz, or in a contact "14" for the band.
Frequency frequency_said(std::string text, bool contact) {
    std::erase(text, ' ');
    if (contact)
        for (const auto& [said, band] : on_paper)
            if (text == said) return {0, band};
    if (band_start(small(text))) return {0, small(text)};
    if (text.ends_with('m') || text.ends_with('M')) throw Refused("That isn't a band.");
    std::replace(text.begin(), text.end(), ',', '.');
    if (!fits(text, "[0-9]+([.][0-9]*)?|[.][0-9]+")) throw Refused("That isn't a frequency.");
    const double number = std::strtod(text.c_str(), nullptr);
    const bool ham_mhz = (number >= 902 && number <= 928) || (number >= 1240 && number <= 1300);
    const bool khz = is_figures(text) && number >= 500 && number <= 29'999 && !ham_mhz;
    const int64_t hz = khz ? std::llround(number * 1000) : hertz(text);
    if (!hz) throw Refused("That isn't a frequency.");
    return {hz, log_band(hz)};
}
}  // namespace

std::string capitals(std::string text) {
    for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return text;
}
std::string small(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

// ---- Bands and frequencies

std::string log_band(int64_t hz) {
    for (const auto& b : log_bands)
        if (hz >= b.from_khz * 1000 && hz <= b.to_khz * 1000) return b.name;
    return "";
}

int64_t band_start(const std::string& band) {
    for (const auto& b : log_bands)
        if (band == b.name) return b.from_khz * 1000;
    return 0;
}

int64_t hertz(const std::string& mhz) {
    const double hz = std::strtod(mhz.c_str(), nullptr) * 1e6;
    return hz >= 1 && hz <= static_cast<double>(highest_hz) ? std::llround(hz) : 0;
}

std::string megahertz(int64_t hz) {
    return std::to_string(hz / 1'000'000) + "." + std::to_string(1'000'000 + hz % 1'000'000).substr(1);
}

bool in_cb(int64_t hz) {
    return hz > 26'500'000 && hz < 27'950'000;
}

std::optional<Frequency> given_frequency(const json& given, bool contact) {
    if (given.contains("hz")) {
        const double hz = given["hz"].is_number() ? given["hz"].get<double>() : -1;
        if (!(hz >= 0 && hz <= static_cast<double>(highest_hz))) throw Refused("That isn't a frequency.");
        if (hz >= 1) return Frequency{std::llround(hz), log_band(std::llround(hz))};
    }
    if (given.contains("freq"))
        if (const std::string said = plain_text(given["freq"], "The frequency", 20); !said.empty())
            return frequency_said(said, contact);
    if (given.contains("band")) {
        const std::string band = small(plain_text(given["band"], "The band", 10));
        if (!band.empty() && !band_start(band)) throw Refused("That isn't a band.");
        return Frequency{0, band};
    }
    if (given.contains("hz") || given.contains("freq")) return Frequency{};
    return {};
}

// ---- Modes

std::string log_mode(const std::string& mode) {
    const auto of_radio = mode_from(mode);
    if (!of_radio) return mode;
    switch (*of_radio) {
        case Mode::lsb:
        case Mode::lsb_d:
            return "LSB";
        case Mode::usb:
        case Mode::usb_d:
            return "USB";
        case Mode::cw:
        case Mode::cw_r:
            return "CW";
        case Mode::am:
        case Mode::sam:
            return "AM";
        case Mode::fm:
        case Mode::wfm:
            return "FM";
    }
    return mode;
}

AdifMode adif_mode(const std::string& given) {
    std::string name = capitals(log_mode(given));
    if (name.starts_with("OLIVIA ")) return {"OLIVIA", name};
    if (name.starts_with("BPSK")) name.erase(0, 1);  // what others call PSK31, PSK63 and so on
    for (const auto& m : modes)
        if (!name.empty() && ("," + std::string(m.parts) + ",").find("," + name + ",") != std::string::npos)
            return {m.name, name};
    return {name, ""};
}

AdifMode given_mode(const json& given) {
    const AdifMode mode = adif_mode(plain_text(given, "The mode", 20));
    if (mode.mode.empty()) throw Refused("Add the mode first.");
    if (std::none_of(std::begin(modes), std::end(modes), [&](const auto& m) { return mode.mode == m.name; }))
        throw Refused("That isn't a mode.");
    return mode;
}

std::string mode_name(const std::string& mode, const std::string& submode) {
    if (submode.starts_with("OLIVIA ")) return "Olivia " + submode.substr(7);
    return submode.empty() ? mode : submode;
}

// ---- Callsigns, names and grid squares

bool is_callsign(const std::string& text) {
    return text.size() >= 3 && text.size() <= 15 && text.front() != '/' && text.back() != '/' &&
           std::all_of(text.begin(), text.end(),
                       [](char c) { return is_figure(c) || is_capital(c) || c == '/'; }) &&
           std::any_of(text.begin(), text.end(), is_figure) &&
           std::any_of(text.begin(), text.end(), is_capital);
}

std::string check_call(const json& given) {
    const std::string call = capitals(plain_text(given, "The callsign", 40));
    if (!is_callsign(call)) throw Refused("That isn't a callsign.");
    return call;
}

std::string check_name(const json& given) {
    const std::string name = plain_text(given, "The name", 31);
    const bool one_word = name.find(' ') == std::string::npos;
    // One word with a letter and a figure is a callsign, or something like it.
    const bool both =
        std::any_of(name.begin(), name.end(), is_figure) &&
        std::any_of(name.begin(), name.end(), [](char c) { return is_capital(capitals({c})[0]); });
    return one_word && both ? capitals(name) : name;
}

std::string check_grid(const json& given) {
    const std::string grid = capitals(plain_text(given, "The grid square", 40));
    if (!grid.empty() && (grid.size() == 2 || !grid_position(grid)))
        throw Refused("A grid square looks like this: IO91WM.");
    return grid;
}

// ---- Times

Written written(int64_t at) {
    const std::time_t t = at;
    std::tm utc{};
    char date[16] = "", time[16] = "";
    if (!gmtime_r(&t, &utc) || !std::strftime(date, sizeof date, "%Y%m%d", &utc)) return {};
    std::strftime(time, sizeof time, "%H%M%S", &utc);
    return {date, time};
}

std::optional<int64_t> time_of(const std::string& date, const std::string& time) {
    using namespace std::chrono;
    if (date.size() != 8 || !is_figures(date + time)) return {};
    if (!time.empty() && time.size() != 4 && time.size() != 6) return {};
    const std::string t = (time + "000000").substr(0, 6);
    const year_month_day d{year(std::stoi(date.substr(0, 4))),
                           month(static_cast<unsigned>(std::stoi(date.substr(4, 2)))),
                           std::chrono::day(static_cast<unsigned>(std::stoi(date.substr(6))))};
    const int h = std::stoi(t.substr(0, 2)), m = std::stoi(t.substr(2, 2)), s = std::stoi(t.substr(4));
    if (!d.ok() || h > 23 || m > 59 || s > 59) return {};
    return (sys_days(d) + hours(h) + minutes(m) + seconds(s)).time_since_epoch().count();
}

bool clock_is_set() {
    return std::time(nullptr) >= clock_start;
}

Written given_time(const json& given, Written when) {
    if (given.contains("at")) {
        const double at = given["at"].is_number() ? given["at"].get<double>() : 0;
        if (std::abs(at) > 1e11) throw Refused("There's no such time.");
        when = at == 0 ? Written{} : written(static_cast<int64_t>(at));
    }
    if (given.contains("qso_date")) when.date = plain_text(given["qso_date"], "The date", 40);
    if (given.contains("time_on")) when.time = plain_text(given["time_on"], "The time", 40);
    if (when.date.empty()) throw Refused("Add the date and time first.");
    if (!time_of(when.date, "")) throw Refused("There's no such date. Type it like 2019-05-03.");
    if (when.time.empty()) throw Refused("Add the time first.");
    const auto at = time_of(when.date, when.time);
    if (!at) throw Refused("There's no such time.");
    if (*at < from_1930) throw Refused("The logbook goes back to 1930.");
    if (clock_is_set() && *at > std::time(nullptr) + 300) throw Refused("That time is still to come.");
    return when;
}
}  // namespace ox
