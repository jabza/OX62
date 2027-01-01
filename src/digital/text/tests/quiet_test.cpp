// Where nobody sends nothing is written, and no signal is found.
#include "check.hpp"
#include "made_text.hpp"

using namespace ox::digital::text;
using ox::digital::rate;

namespace {
void nothing_made_up() {
    constexpr double seconds = 60;
    Band noise(seconds), crackles(seconds), carrier(seconds), silence(seconds), loud(seconds),
        carriers(seconds), morse(seconds);
    noise.noise(0.1F, 0);
    crackles.noise(0.02F, 0);
    crackles.crackles(0.8F);
    carrier.noise(0.02F, 0);
    carrier.carrier(1500, 0.2F);
    loud.noise(30, 0);
    carriers.noise(0.02F, 0);
    carriers.carrier(1500, 0.2F);
    carriers.carrier(1530, 0.2F);
    morse.noise(0.02F, 0);
    morse.morse(1500, 0.2F);
    const std::pair<const char*, const Samples*> all[] = {
        {"noise", &noise.sound},     {"crackles", &crackles.sound},  {"a carrier", &carrier.sound},
        {"silence", &silence.sound}, {"much too loud", &loud.sound}, {"two carriers", &carriers.sound},
        {"Morse", &morse.sound}};
    for (const TextMode& m : text_modes())
        for (const auto& [name, sound] : all) {
            const std::string got = read(m.name, m.kinds.front().name, *sound, 1500);
            CHECK(got.size() <= 3 || !std::printf("%s, %s: %s\n", m.name.c_str(), name, got.c_str()));
        }
}

void nothing_found() {
    for (const TextMode& m : text_modes()) {
        Band nobody(10);
        nobody.noise(0.35F, 5);
        nobody.carrier(1000, 0.2F);
        CHECK(signals(m.name, m.kinds.front().name, nobody.sound).empty());
    }
    // The sound begins: nothing at all at first, then noise that isn't smooth yet.
    for (const auto& [mode, kind] :
         {std::pair("psk31", ""), {"psk63", ""}, {"rtty", "ham"}, {"rtty", "weather"}})
        for (unsigned seed = 1; seed <= 10; ++seed) {
            Band begins(5, seed);
            begins.noise(0.1F, 0);
            std::fill_n(begins.sound.begin(), rate / 2, 0.F);
            for (const double s : {1.5, 2., 3., 5.}) {
                const auto some = begins.sound.begin() + static_cast<long>(s * rate);
                CHECK(signals(mode, kind, {begins.sound.begin(), some}).empty());
            }
        }
}
}  // namespace

int main() {
    nothing_made_up();
    nothing_found();
    return checks_failed();
}
