// What a noise comes from, each kind with noise made up for it, and the walk towards it.
#include "scanner/noise.hpp"

#include <map>

#include "check.hpp"
#include "scanner/hunt.hpp"
#include "scanner/tests/air.hpp"

using namespace ox::scanner;

namespace {
constexpr double quiet = -128;

// As strong as the noise of the sky and of everything far away, in one point of the picture.
double far_away(double hz, double at_3_mhz = -108) {
    return std::max(at_3_mhz - 28 * std::log10(hz / 3e6), -140.);
}

// All the places, twice, some seconds apart.
NoiseClues look(const std::function<air::Air(int pass)>& what, int region = 1) {
    NoiseClues clues;
    clues.region = region;
    for (const NoisePlace& p : noise_places(region)) clues.seen.push_back({p, {}, {}});
    for (const int pass : {0, 1}) {
        air::Air a = what(pass);
        a.seed += static_cast<unsigned>(pass);
        air::Maker radio(a);
        for (NoiseSeen& s : clues.seen) {
            Mean mean;
            for (int i = 0; i < 28; ++i) mean.add(radio.look(static_cast<double>(s.place.hz)));
            (pass ? s.second : s.first) = mean.picture();
        }
    }
    return clues;
}

// Stations as they are everywhere, which mustn't be taken for a noise.
std::vector<air::Carrier> stations(int pass) {
    std::vector<air::Carrier> all;
    for (int band : {1'840, 3'573, 7'074, 10'136, 14'074, 18'100, 21'074, 24'915, 28'074})
        for (int i = 0; i < 6; ++i)
            all.push_back({band * 1000. + i * 400 + pass * 150, -95. + (i * 7 + pass * 5) % 11});
    return all;
}

// A switching supply: humps that are step_hz apart.
double humps(double hz, double step_hz, double by_hz = 0) {
    return -120 + 16 * std::pow(std::cos(M_PI * (hz - by_hz) / step_hz), 2);
}

bool in_a_ham_band(double hz) {
    for (const NoisePlace& p : noise_places(1))
        if (hz >= static_cast<double>(p.from_hz) && hz <= static_cast<double>(p.to_hz)) return true;
    return false;
}

void how_strong_it_is() {
    // -125 dBm in each point of 751 Hz is -120 in the 2.4 kHz of SSB. Two strong stations change nothing.
    const auto clues = look([](int pass) { return air::Air{.carriers = stations(pass)}; });
    for (const NoiseSeen& s : clues.seen) {
        if (s.place.band.empty()) continue;
        const BandNoise b = band_noise(s);
        CHECK(std::abs(b.dbm + 120) < 2);
        CHECK(b.hz >= s.place.from_hz && b.hz <= s.place.to_hz);
        for (const auto& c : stations(1)) CHECK(std::abs(static_cast<double>(b.hz) - c.hz) > 1000);
    }
    CHECK_EQ(noise_places(1).size(), 15u);
}

void hardly_any() {
    const NoiseKind k = noise_kind(
        look([](int p) { return air::Air{.noise = [](double) { return quiet; }, .carriers = stations(p)}; }));
    CHECK_EQ(k.kind, "none");
}

void just_nature() {
    const NoiseKind k = noise_kind(look([](int p) {
        return air::Air{.noise = [](double hz) { return far_away(hz); }, .carriers = stations(p)};
    }));
    CHECK_EQ(k.kind, "nature");
    CHECK_EQ(k.name, "Just nature");
}

void a_charger() {
    // 65 kHz apart, and 4 kHz further on at the second look.
    const auto charger = [](int pass) {
        return air::Air{.noise =
                            [pass](double hz) {
                                return std::max(far_away(hz),
                                                hz < 15e6 ? humps(hz, 65'000, pass * 4000) : quiet);
                            },
                        .carriers = stations(pass)};
    };
    NoiseClues clues = look(charger);
    NoiseKind k = noise_kind(clues);
    CHECK_EQ(k.kind, "switching");
    CHECK_EQ(k.sure, "Fairly sure");
    CHECK(k.humps);
    CHECK(k.why.find("65 kHz") != std::string::npos || k.why.find("64 kHz") != std::string::npos ||
          k.why.find("66 kHz") != std::string::npos);
    CHECK(k.why.find("they wander") != std::string::npos);

    // By day, and it wasn't there at night.
    clues.day = true;
    clues.kept = NoiseKept{.humps = false, .day = false};
    k = noise_kind(clues);
    CHECK_EQ(k.kind, "solar");
    CHECK_EQ(k.sure, "Perhaps");
    for (const NoiseKept& other : {NoiseKept{true, false}, NoiseKept{false, true}}) {
        clues.kept = other;
        CHECK_EQ(noise_kind(clues).kind, "switching");
    }
    clues.kept = NoiseKept{false, false};
    clues.day = false;
    CHECK_EQ(noise_kind(clues).kind, "switching");
}

void humps_of_many_widths() {
    for (const double step : {20'500., 34'000., 65'000., 100'000., 132'000., 180'000.}) {
        air::Maker radio({.noise = [step](double hz) { return humps(hz, step); }, .carriers = {}});
        Mean mean;
        for (int i = 0; i < 28; ++i) mean.add(radio.look(7'090'000));
        const auto h = humps_in(mean.picture());
        CHECK(h.has_value());
        if (h) CHECK_EQ(std::lround(h->step_hz / step * 25), 25);  // within 2%
    }
    // Noise and a few stations have none.
    air::Maker radio({.carriers = stations(0)});
    Mean mean;
    for (int i = 0; i < 28; ++i) mean.add(radio.look(7'090'000));
    CHECK(!humps_in(mean.picture()));
}

void boxes_on_the_mains() {
    // Strong everywhere but in the ham bands.
    const NoiseKind k = noise_kind(look([](int p) {
        return air::Air{
            .noise =
                [](double hz) { return hz > 2e6 && hz < 28e6 && !in_a_ham_band(hz) ? -95. : far_away(hz); },
            .carriers = stations(p)};
    }));
    CHECK_EQ(k.kind, "powerline");
    CHECK_EQ(k.sure, "Fairly sure");
    CHECK(k.why.find("40m") != std::string::npos);
}

void broadband_on_the_phone_line() {
    const NoiseKind k = noise_kind(look([](int p) {
        return air::Air{.noise =
                            [](double hz) {
                                const bool hiss = (hz > 3.75e6 && hz < 5.2e6) || (hz > 8.5e6 && hz < 12e6);
                                return std::max(hiss ? -105. : -200., far_away(hz, -118));
                            },
                        .carriers = stations(p)};
    }));
    CHECK_EQ(k.kind, "phone_line");
    CHECK_EQ(k.sure, "Fairly sure");
    CHECK(k.why.find("3.75") != std::string::npos && k.why.find("8.5") != std::string::npos);
}

void a_clock() {
    const auto box = [](int pass) {
        air::Air a{.noise = [](double hz) { return far_away(hz); }, .carriers = stations(pass)};
        for (const double hz : {3.72e6, 7.11e6, 7.16e6, 14.16e6, 14.2e6, 21.2e6})
            a.carriers.push_back({hz, -88});
        return a;
    };
    NoiseClues clues = look(box);
    CHECK_EQ(noise_kind(clues).kind, "clocks");
    // The radio doesn't blame itself.
    clues.birdies = {3'720'000, 7'110'000, 7'160'000, 14'160'000, 14'200'000, 21'200'000};
    CHECK_EQ(noise_kind(clues).kind, "nature");
}

// A dimmer's buzz as it's heard in AM: bursts at twice the frequency of the mains, in hiss.
std::vector<float> buzz(double hz, double seconds, double strength) {
    constexpr int rate = 24'000;
    std::mt19937 dice(50);
    std::normal_distribution<float> hiss(0, 0.05F);
    std::vector<float> out;
    for (int i = 0; i < seconds * rate; ++i) {
        const double turn = std::fmod(i * hz / rate, 1);
        out.push_back(hiss(dice) * static_cast<float>(1 + (turn < 0.1 ? strength : 0)));
    }
    return out;
}

void the_mains() {
    for (const int hz : {100, 120}) {
        CHECK_EQ(mains_buzz(buzz(hz, 3, 3), 24'000).value_or(0), hz);
        CHECK_EQ(mains_buzz(buzz(hz * 1.0005, 3, 3), 24'000).value_or(0), hz);  // the mains are never exact
    }
    CHECK(!mains_buzz(buzz(100, 3, 0), 24'000));    // hiss alone
    CHECK(!mains_buzz(buzz(110, 3, 3), 24'000));    // a buzz, and no mains
    CHECK(!mains_buzz(buzz(100, 0.5, 3), 24'000));  // too short to tell
    CHECK(!mains_buzz({}, 24'000));
    // A tone of 100 Hz isn't a buzz either: it's as loud all the time.
    std::vector<float> tone;
    for (int i = 0; i < 72'000; ++i)
        tone.push_back(0.3F * static_cast<float>(std::sin(2 * M_PI * 50 * i / 24'000.)));
    CHECK(mains_buzz(tone, 24'000).value_or(100) == 100);

    NoiseClues clues = look([](int p) {
        return air::Air{.noise = [](double hz) { return far_away(hz, -95); }, .carriers = stations(p)};
    });
    clues.heard = {{"160m", 100}, {"80m", 100}};
    NoiseKind k = noise_kind(clues);
    CHECK_EQ(k.kind, "mains");
    CHECK_EQ(k.sure, "Fairly sure");
    CHECK_EQ(k.why, "It buzzes at 100 Hz, twice the frequency of the mains, on 160m and 80m.");
    clues.heard = {{"160m", {}}, {"80m", 120}};
    k = noise_kind(clues);
    CHECK_EQ(k.sure, "Perhaps");
}

void no_idea() {
    // Strong in the middle of everything and nothing else.
    const NoiseKind k = noise_kind(look([](int p) {
        return air::Air{.noise = [](double hz) { return hz > 10e6 && hz < 19e6 ? -95. : -125.; },
                        .carriers = stations(p)};
    }));
    CHECK_EQ(k.kind, "unknown");
    CHECK_EQ(k.sure, "Not sure what it is");
}

// ---- The walk

struct Walk {
    Hunt hunt;
    Ms now = 1000;
    void go(double seconds, double from, double to) {
        for (int i = 0; i < seconds * 10; ++i, now += 100)
            hunt.reading(now, from + (to - from) * i / (seconds * 10));
    }
};

void towards_it() {
    Walk w;
    CHECK(!w.hunt.now());
    CHECK(!w.hunt.mark(w.now));
    w.go(3, -100, -100);
    CHECK(w.hunt.trend() == Hunt::Trend::unknown);
    w.go(8, -100, -100);
    CHECK_EQ(w.hunt.words(), "About the same.");
    w.go(10, -100, -85);
    CHECK_EQ(w.hunt.words(), "Louder: you're getting closer. This is the loudest so far.");
    CHECK(w.hunt.mark(w.now));
    w.go(10, -85, -95);
    CHECK_EQ(w.hunt.words(), "Quieter. It was loudest at mark 1.");
    CHECK(w.hunt.mark(w.now));
    w.go(5, -95, -90);
    CHECK_EQ(w.hunt.words(), "Louder: you're getting closer.");
    CHECK_EQ(w.hunt.loudest_mark(), 1);
    CHECK(w.hunt.line(w.now).size() >= 70 && w.hunt.line(w.now).size() <= 75);
    w.go(120, -90, -90);
    CHECK(w.hunt.line(w.now).size() >= 119 && w.hunt.line(w.now).size() <= 121);  // one minute
    // 1 dB is nothing.
    w.go(5, -90, -89);
    CHECK_EQ(w.hunt.words(), "About the same.");

    // On another band everything begins anew, but for the marks.
    w.hunt.moved();
    CHECK(w.hunt.trend() == Hunt::Trend::unknown && w.hunt.line(w.now).empty());
    CHECK_EQ(w.hunt.marks().size(), 2u);
    w.go(1, -90, -90);
    for (int i = 0; i < 7; ++i) CHECK(w.hunt.mark(w.now));
    CHECK(!w.hunt.mark(w.now));  // nine are enough
    CHECK_EQ(w.hunt.marks().back().n, 9);
    w.hunt.clear();
    CHECK_EQ(w.hunt.loudest_mark(), 0);
    CHECK(w.hunt.mark(w.now));
    CHECK_EQ(w.hunt.marks()[0].n, 1);
}
}  // namespace

int main() {
    how_strong_it_is();
    hardly_any();
    just_nature();
    a_charger();
    humps_of_many_widths();
    boxes_on_the_mains();
    broadband_on_the_phone_line();
    a_clock();
    the_mains();
    no_idea();
    towards_it();
    return checks_failed();
}
