// The codes against what others send, how well each mode is read, and which signals are found.
#include <map>

#include "check.hpp"
#include "digital/text/shapes.hpp"
#include "digital/text/varicode.hpp"
#include "made_text.hpp"

using namespace ox::digital::text;
using ox::digital::rate, ox::digital::sent_mark_hz;

namespace {
const std::string words =
    "CQ CQ de Q9XYZ Q9XYZ pse k. Good evening, the weather here is fine: 12 degrees and no wind. My antenna "
    "is "
    "a wire of 20 metres in an old apple tree, and the power is 5 watts. How do you copy? 599 599 ";
const std::string capitals = [] {
    std::string s = words;
    for (char& c : s) c = static_cast<char>(std::toupper(c));
    return s;
}();

Typed made(const std::string& mode, const std::string& kind, const std::string& text) {
    return mode_called(mode).sends(kind, text);
}
// The weather service's letters, which we can read and never send.
Typed weather_report(const std::string& text) {
    return rtty_sound(*rtty_kind("weather"), text);
}

// ---- The codes

void teletype_code() {
    using namespace teletype;
    std::string letters, american, international;
    for (int c = 0; c < 32; ++c) {
        for (auto [to, figures, weather] :
             {std::tuple(&letters, false, false), {&american, true, false}, {&international, true, true}}) {
            const char shown = character(c, figures, weather);
            *to += shown ? shown : '_';
        }
    }
    CHECK_EQ(letters, "_E\nA SIU\rDRJNFCKTZLWHYPQOBG_MXV_");
    CHECK_EQ(american, "_3\n- _87\r$4',!:(5\")2#6019?&_./;_");
    CHECK_EQ(international, "_3\n- '87\r_4_,_:(5+)2_6019?__./=_");
    // CQ, a space, to figures, 5, to letters, K
    const Coded c = coded("cq 5k\x01", false);
    CHECK_EQ(c.text, "CQ 5K");
    std::vector<int> all;
    for (const auto& row : c.codes) all.insert(all.end(), row.begin(), row.end());
    CHECK((all == std::vector<int>{14, 23, 4, 27, 16, 31, 15}));
}

void varicode_code() {
    std::map<std::string_view, int> seen;
    for (int c = 0; c < 128; ++c) {
        const std::string_view code = varicode[static_cast<size_t>(c)];
        CHECK(!code.empty() && code.front() == '1' && code.back() == '1');
        CHECK(code.find("00") == code.npos && code.size() <= 10);
        CHECK(seen.emplace(code, c).second);
    }
    for (const auto& [letter, code] : {std::pair(' ', "1"),
                                       {'e', "11"},
                                       {'t', "101"},
                                       {'o', "111"},
                                       {'a', "1011"},
                                       {'E', "1110111"},
                                       {'0', "10110111"},
                                       {'Z', "1010101101"},
                                       {'~', "1011010111"},
                                       {'\n', "11101"},
                                       {'\r', "11111"}})
        CHECK_EQ(varicode[static_cast<size_t>(letter)], code);
}

// Which of the tones is on the air, one after the other.
std::vector<int> tones_in(const Samples& sound, int tones, size_t from, size_t count) {
    constexpr size_t step = 384, length = 4 * step;
    std::vector<int> all;
    for (size_t n = from; n < from + count; ++n) {
        float best = 0;
        int which = -1;
        for (int t = 0; t < tones; ++t) {
            const double hz = sent_mark_hz + (t - (tones - 1) / 2.) * 31.25;
            Complex sum = 0;
            for (size_t i = 0; i < length; ++i) {
                const double at = static_cast<double>(i);
                const auto shape = static_cast<float>(1 - 2.1373197349 * std::cos(2 * M_PI * at / length) +
                                                      1.1207588117 * std::cos(4 * M_PI * at / length));
                sum += sound[n * step + i] * shape * turned(-hz / rate * at);
            }
            if (std::abs(sum) > best) {
                best = std::abs(sum);
                which = t;
            }
        }
        all.push_back(which);
    }
    return all;
}

// The same tones as from the program of Pawel Jalocha, who made this mode.
void olivia_code() {
    const std::vector<int> of_8 = {7, 4, 3, 6, 4, 1, 6, 0, 4, 1, 0, 6, 3, 1, 2, 4, 1, 5, 0, 5, 2, 1,
                                   2, 6, 5, 4, 4, 5, 2, 2, 1, 5, 3, 3, 7, 3, 1, 7, 5, 1, 6, 4, 7, 7,
                                   0, 7, 2, 7, 7, 4, 4, 3, 4, 2, 4, 7, 3, 4, 7, 2, 3, 4, 5, 7};
    const std::vector<int> of_16 = {7,  7,  11, 1,  4,  9,  8,  4,  4, 12, 10, 14, 3,  2,  7, 10,
                                    15, 11, 7,  11, 0,  6,  3,  10, 0, 13, 15, 2,  14, 15, 2, 11,
                                    13, 6,  0,  8,  10, 10, 10, 1,  4, 8,  10, 9,  11, 15, 9, 6,
                                    5,  2,  11, 14, 6,  1,  11, 11, 4, 3,  13, 13, 13, 3,  4, 0};
    const std::vector<int> of_32 = {11, 25, 21, 10, 19, 1,  7,  4,  16, 2,  15, 12, 22, 16, 6,  9,
                                    2,  19, 22, 31, 16, 8,  20, 8,  31, 11, 0,  23, 1,  12, 3,  16,
                                    9,  24, 31, 9,  7,  12, 2,  22, 11, 16, 1,  2,  25, 1,  12, 31,
                                    16, 7,  16, 14, 7,  16, 19, 11, 18, 15, 28, 20, 30, 11, 5,  25};
    const auto fifth_block = [](const std::string& kind, int tones, const std::string& text) {
        return tones_in(made("olivia", kind, text).wave.samples, tones, 4 * 64, 64);
    };
    CHECK(fifth_block("8/250", 8, " CQ") == of_8);
    CHECK(fifth_block("16/500", 16, "CQ d") == of_16);
    CHECK(fifth_block("32/1000", 32, "Q de ") == of_32);
}

// ---- What goes out

// How much of the sound is further from the mark than this, in dB of all of it.
double beside(const Samples& sound, float away_hz) {
    size_t size = 1;
    while (size < sound.size()) size *= 2;
    std::vector<Complex> x(sound.begin(), sound.end());
    x.resize(size);
    Fourier{size}(x);
    double all = 0, outside = 0;
    for (size_t i = 0; i < size / 2; ++i) {
        const double hz = static_cast<double>(i) * rate / static_cast<double>(size), power = std::norm(x[i]);
        all += power;
        if (std::fabs(hz - sent_mark_hz) > away_hz) outside += power;
    }
    return 10 * std::log10(outside / all);
}

void what_goes_out() {
    struct {
        const char *mode, *kind;
        float width_hz;  // from the mark, three times what the signal needs
    } const all[] = {{"rtty", "ham", 400},      {"rtty", "reversed", 400}, {"psk31", "", 90},
                     {"psk63", "", 180},        {"olivia", "8/250", 300},  {"olivia", "16/500", 500},
                     {"olivia", "32/1000", 800}};
    for (const auto& m : all) {
        const Typed t = made(m.mode, m.kind, "CQ de Q0ABC");
        const Samples& s = t.wave.samples;
        const float top = std::fabs(*std::max_element(
            s.begin(), s.end(), [](float a, float b) { return std::fabs(a) < std::fabs(b); }));
        CHECK(top > 0.95F && top <= 1);
        // No click where it begins or ends: cut off in the middle it would be 25 dB more.
        CHECK(std::fabs(s.front()) < 0.01F && std::fabs(s.back()) < 0.01F);
        const double loud = beside(s, m.width_hz);
        CHECK(loud < -45 || !std::printf("%s %s: %.1f dB\n", m.mode, m.kind, loud));
        const Samples cut(s.begin() + static_cast<long>(s.size()) / 3,
                          s.end() - static_cast<long>(s.size()) / 3);
        CHECK(beside(cut, m.width_hz) > loud + 6);

        CHECK_EQ(t.wave.text.size(), t.out_at.size());
        CHECK(std::is_sorted(t.out_at.begin(), t.out_at.end()));
        CHECK(t.out_at.front() > 0.3 && t.out_at.back() <= static_cast<double>(s.size()) / rate);
    }
    CHECK_EQ(made("rtty", "ham", "cq de q0abc, ok? ~").wave.text, "CQ DE Q0ABC, OK? ");
    CHECK_EQ(made("psk31", "", "a\xC3\xA9\tz~\n").wave.text, "az~\n");
    for (const TextMode& m : text_modes()) CHECK(m.sends(m.kinds.front().name, "\x01\xFF").wave.text.empty());
    CHECK(made("rtty", "weather", "CQ").wave.text.empty());
    CHECK(made("rtty", "weather", "CQ").wave.samples.empty());
}

// ---- What is read

struct Case {
    const char *mode, *kind;
    double snr_db;
    double right;  // of 100
};

Samples on_the_air(const Case& c, const std::string& text, float hz, double fading_hz = 0) {
    const Typed t = *c.kind == 'w' ? weather_report(text) : made(c.mode, c.kind, text);
    auto signal = at_zero(t.wave.samples);
    const float level = rms(at(signal, hz));
    if (fading_hz > 0) signal = faded(signal, fading_hz, 0.001, 5);
    Band band(static_cast<double>(signal.size()) / rate + 8);
    band.add(3, at(signal, hz));
    band.noise(level, c.snr_db);
    return band.sound;
}

void read_well() {
    const Case all[] = {{"rtty", "ham", -4, 98},       {"rtty", "reversed", -4, 98},
                        {"rtty", "weather", -3, 98},   {"psk31", "", -8, 98},
                        {"psk63", "", -5, 98},         {"olivia", "8/250", -11, 97},
                        {"olivia", "16/500", -11, 97}, {"olivia", "32/1000", -10, 97}};
    for (const Case& c : all) {
        const std::string text = *c.mode == 'r' ? capitals : words;
        const std::string got = read(c.mode, c.kind, on_the_air(c, text, 900), 900);
        const double right = read_right(text, got);
        std::printf("%s %s at %.0f dB: %.1f of 100\n", c.mode, c.kind, c.snr_db, right);
        CHECK(right >= c.right || !std::printf("%s\n", got.c_str()));
    }
}

void read_through_fading() {
    for (const Case& c : {Case{"rtty", "ham", 3, 88}, {"psk31", "", 3, 88}, {"olivia", "16/500", -7, 92}}) {
        const std::string text = *c.mode == 'r' ? capitals : words;
        const std::string got = read(c.mode, c.kind, on_the_air(c, text, 1700, 0.5), 1700);
        const double right = read_right(text, got);
        std::printf("%s %s, fading, %.0f dB: %.1f of 100\n", c.mode, c.kind, c.snr_db, right);
        CHECK(right >= c.right || !std::printf("%s\n", got.c_str()));
    }
}

// ---- Which signals there are

void which_signals() {
    const std::string text = "CQ CQ de Q9XYZ Q9XYZ Q9XYZ pse k, any station is welcome";
    for (const auto& [mode, kind, near] : {std::tuple("psk31", "", 6.F),
                                           {"psk63", "", 10.F},
                                           {"rtty", "ham", 15.F},
                                           {"olivia", "8/250", 20.F}}) {
        const auto signal = at_zero(made(mode, kind, text).wave.samples);
        Band band(std::min(10., static_cast<double>(signal.size()) / rate));
        const std::vector<float> places = {550, 1400, 2300};
        for (const float hz : places) band.add(0, at(signal, hz), hz == 1400 ? 1 : 0.5F);
        band.carrier(1850, 0.3F);
        band.noise(0.35F, 5);
        const std::vector<float> got = signals(mode, kind, band.sound);
        bool all = got.size() == places.size();
        for (size_t i = 0; all && i < got.size(); ++i) all = std::fabs(got[i] - places[i]) <= near;
        CHECK(all);
        if (!all)
            for (const float hz : got) std::printf("%s: %.0f\n", mode, hz);
    }
}
}  // namespace

int main() {
    teletype_code();
    varicode_code();
    olivia_code();
    what_goes_out();
    read_well();
    read_through_fading();
    which_signals();
    return checks_failed();
}
