// What our sender makes, our reader reads: with the real wsjt-codec, from tools/decoders/wsjt-codec.sh. The
// signals are in noise, as strong as is said, and that is what the reader has to say too. No callsign begins
// with 1Q, and one with Q alone can't be sent.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <random>

#include "check.hpp"
#include "digital/turns/wsjt_reader.hpp"
#include "digital/turns/wsjt_sender.hpp"
#include "until.hpp"

using namespace ox::digital;
using ox::Loop, ox::wait_for;

namespace {
constexpr double day = 20'820 * 86400.0;

struct Signal {
    std::string text;
    double hz, snr_db;
    double late_s = 0;
};

struct Mode {
    std::string sent_as;
    double begins_s;  // after the turn did
    int faster;
    double usual_late_s;  // WSJT-X counts from half a second into the turn in FT4 too, and sends at 0.3
    WsjtMode read;
};
const Mode ft8{"FT8", 0.5, 1, 0, {.name = "FT8", .turn_s = 15, .wanted_s = 14.4, .looks = {2}}};
const Mode ft4{"FT4", 0.3, 1, -0.15, {.name = "FT4", .turn_s = 7.5, .wanted_s = 6.048, .looks = {1, 3}}};
const Mode ft2{
    "FT4",
    0.15,
    2,
    -0.075,
    {.name = "FT4", .turn_s = 3.75, .wanted_s = 3.024, .looks = {1, 3}, .later_s = 0.35, .slower = 2}};
const Mode wspr{"WSPR",
                1,
                1,
                0,
                {.name = "WSPR",
                 .turn_s = 120,
                 .wanted_s = 114,
                 .looks = {3},
                 .step_s = 0.63,
                 .cores = 2,
                 .low_hz = 1400,
                 .high_hz = 1600}};

struct Bench {
    Loop loop;
    ox::digital::Clock clock;
    std::vector<Row> rows;
    std::vector<Effort> efforts;
    Mode mode;
    std::unique_ptr<Sender> sender;
    std::unique_ptr<Reader> reader;

    explicit Bench(const Mode& m) : mode(m) {
        sender = wsjt_sender(start(), m.sent_as, m.faster);
        reader = wsjt_reader(start(), m.read);
        wait_for(loop, 200);
    }
    Start start() {
        Finds f;
        f.row = [this](const Row& r) { rows.push_back(r); };
        f.effort = [this](const Effort& e) { efforts.push_back(e); };
        f.reading = [](bool) {};
        return {loop, clock, "", {"1Q0ABC", "IO91WM", ""}, 1500, false, f};
    }
    Wave made(const std::string& text) {
        std::vector<Wave> waves;
        std::string no;
        sender->make(
            {text, ""}, [&](std::vector<Wave> w) { waves = std::move(w); },
            [&](const std::string& why) { no = why; });
        wait_for(loop, 20'000, [&] { return !waves.empty() || !no.empty(); });
        CHECK_EQ(no, "");
        return waves.empty() ? Wave{} : waves[0];
    }
    // Moved from where it's sent to where it's heard, as Radio does with the dial.
    static void add(std::vector<float>& sound, const std::vector<float>& wave, double begins_s, double by_hz,
                    float loud) {
        // The wave and the same a quarter of a turn later make a signal that can be moved.
        constexpr int half_taps = 100;
        const auto at = static_cast<long>(begins_s * rate);
        const auto n = static_cast<long>(wave.size());
        for (long i = 0; i < n; ++i) {
            double later = 0;
            for (long k = 1; k < half_taps; k += 2) {
                const double h = 2 / (M_PI * static_cast<double>(k)) *
                                 (0.54 + 0.46 * std::cos(M_PI * static_cast<double>(k) / half_taps));
                later += h * ((i >= k ? wave[static_cast<size_t>(i - k)] : 0) -
                              (i + k < n ? wave[static_cast<size_t>(i + k)] : 0));
            }
            const double turn = 2 * M_PI * by_hz * static_cast<double>(i) / rate;
            const double v = wave[static_cast<size_t>(i)] * std::cos(turn) - later * std::sin(turn);
            if (at + i >= 0 && at + i < static_cast<long>(sound.size()))
                sound[static_cast<size_t>(at + i)] += loud * static_cast<float>(v);
        }
    }
    // lost: so many turns before it came as silence, all at once.
    void turn(int number, const std::vector<Signal>& signals, int lost = 0) {
        constexpr double noise = 0.02;
        std::mt19937 random(static_cast<unsigned>(number) + 1);
        std::normal_distribution<float> hiss(0, noise);
        std::vector<float> sound(static_cast<size_t>(mode.read.turn_s * rate));
        for (float& s : sound) s = hiss(random);
        for (const Signal& s : signals) {
            // Noise in 2500 of the 6000 Hz that there are; a sound's power is half the square of its height.
            const double loud = noise * std::sqrt(2 * 2500 / 6000.0 * std::pow(10, s.snr_db / 10));
            add(sound, made(s.text).samples, mode.begins_s + s.late_s, s.hz - sent_mark_hz,
                static_cast<float>(loud));
        }
        const std::vector<float> nothing(static_cast<size_t>(lost * mode.read.turn_s * rate));
        if (lost) reader->hear({day + (number - lost) * mode.read.turn_s, true, nothing});
        for (size_t at = 0; at < sound.size(); at += 240)
            reader->hear({day + number * mode.read.turn_s + static_cast<double>(at) / rate, false,
                          std::span(sound).subspan(at, std::min<size_t>(240, sound.size() - at))});
        const size_t looks =
            mode.read.looks.size() == 1 && mode.sent_as == "FT8" ? 3 : mode.read.looks.size();
        CHECK(wait_for(loop, 60'000, [&] { return efforts.size() >= looks; }));
        wait_for(loop, 100);
    }
    void check(const Signal& s, double hz_off) {
        for (const Row& r : rows) {
            if (r.text != s.text) continue;
            std::printf("%s at %.0f dB: %.0f dB, %.1f Hz, %.2f s\n", s.text.c_str(), s.snr_db, r.snr_db, r.hz,
                        r.late_s);
            CHECK(std::abs(r.snr_db - s.snr_db) <= 2);
            CHECK(std::abs(r.hz - s.hz) <= hz_off);
            CHECK(std::abs(r.late_s - mode.usual_late_s - s.late_s) <= 0.05);
            return;
        }
        std::fprintf(stderr, "    not read: %s\n", s.text.c_str());
        CHECK(false);
    }
};

void test(const char* what, const Mode& mode, const std::vector<Signal>& signals, double hz_off) {
    std::printf("%s\n", what);
    Bench b(mode);
    b.turn(0, signals);
    for (const Signal& s : signals) b.check(s, hz_off);
    CHECK_EQ(b.rows.size(), signals.size());
    CHECK(!b.efforts.empty() &&
          std::abs(b.efforts.back().sound_s - mode.read.wanted_s - mode.read.later_s) < 0.1);
}

// The turn after two minutes of lost sound is read as well as any other.
void after_a_hole() {
    std::puts("After a hole");
    Bench b(ft8);
    const std::vector<Signal> signals{{"CQ 1Q0ABC IO91", 700, -10}, {"1Q9XYZ 1Q0ABC -30", 1500, -15}};
    b.turn(8, signals, 8);
    wait_for(b.loop, 20'000, [&] { return b.rows.size() >= signals.size(); });
    for (const Signal& s : signals) b.check(s, 2);
}
}  // namespace

int main() {
    const char* folder = std::getenv("OX62_DECODERS");
    if (!folder || !std::filesystem::exists(std::string(folder) + "/wsjt-codec")) {
        std::puts("There is no wsjt-codec here. tools/decoders/wsjt-codec.sh makes one.");
        return 77;
    }
    test("FT8", ft8,
         {{"CQ 1Q0ABC IO91", 700, -10}, {"1Q9XYZ 1Q0ABC -30", 1500, -15}, {"1Q0ABC 1Q9XYZ R+07", 2400, 5, 1}},
         2);
    test("FT4", ft4,
         {{"CQ 1Q0ABC IO91", 700, -8}, {"1Q9XYZ 1Q0ABC R-24", 1500, -11}, {"1Q0ABC 1Q9XYZ RR73", 2400, 5}},
         4);
    test("FT2", ft2,
         {{"CQ 1Q0ABC IO91", 700, -5},
          {"1Q9XYZ 1Q0ABC R-24", 1500, -8},
          {"1Q0ABC 1Q9XYZ RR73", 2400, 5, 0.75}},
         8);
    test("WSPR", wspr, {{"1Q0ABC IO91 23", 1430, -20}, {"1Q9XYZ JO22 37", 1520, -10}}, 1);
    after_a_hole();
    return checks_failed();
}
