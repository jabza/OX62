// A picture that we send, read back by our own reader: is it the one that was shown before, with its words?
#include <filesystem>
#include <fstream>
#include <optional>

#include "check.hpp"
#include "digital/pictures/draw.hpp"
#include "digital/pictures/sstv_finder.hpp"
#include "digital/pictures/sstv_sender.hpp"
#include "made_sound.hpp"
#include "until.hpp"

using namespace ox::digital;
using ox::Loop, ox::wait_for;
namespace fs = std::filesystem;

namespace {
double alike(const Raster& a, const Raster& b) {
    if (!CHECK(a.w == b.w && a.h == b.h && a.colours == b.colours)) return 0;
    double sum = 0;
    for (size_t i = 0; i < a.dots.size(); ++i) sum += std::pow(a.dots[i] - b.dots[i], 2);
    return 10 * std::log10(255 * 255 / (sum / static_cast<double>(a.dots.size()) + 1e-9));
}

struct Made {
    std::vector<Wave> waves;
    std::string no;
};

Made make(const Message& m) {
    Loop loop;
    SstvSender sender(loop);
    std::optional<Made> out;
    sender.make(
        m, [&](std::vector<Wave> w) { out = Made{std::move(w), ""}; },
        [&](const std::string& why) { out = Made{{}, why}; });
    CHECK(wait_for(loop, 30'000, [&] { return out.has_value(); }));
    return out.value_or(Made{});
}

void there_and_back(const std::string& kind, double length_s, const std::string& file, double least_db) {
    const Message m{kind + "\nQ9XYZ DE N0CALL\nUR 595", file};
    const Made made = make(m);
    if (!CHECK_EQ(made.waves.size(), 1u)) return;
    const Samples& s = made.waves[0].samples;
    CHECK_EQ(made.waves[0].text, "Q9XYZ DE N0CALL UR 595");
    CHECK(std::abs(static_cast<double>(s.size()) / rate - length_s) < 0.2);
    CHECK(std::abs(s.front()) < 0.05 && std::abs(s.back()) < 0.05);
    for (const float x : s)
        if (!(std::abs(x) <= 1)) {
            CHECK(!"it's louder than the radio takes");
            break;
        }
    std::vector<Drawn> got;
    SstvFinder finder(
        [&](Drawn d) {
            if (d.ended) got.push_back(std::move(d));
        },
        [] {}, [] { return false; });
    Samples heard = noise(1, 0.003f);
    append(heard, s);
    append(heard, noise(3, 0.003f));
    in_pieces(heard, 0, [&](double t, auto piece) { finder.hear(t, piece); });
    if (!CHECK_EQ(got.size(), 1u)) return;
    CHECK_EQ(got[0].kind, kind);
    CHECK(got[0].complete);
    const auto shown = picture_to_send(m);
    if (!CHECK(shown.has_value())) return;
    const double db = alike(got[0].picture, *shown);
    std::printf("%s: %.1f dB\n", kind.c_str(), db);
    CHECK(db > least_db);
}

void what_is_refused(const std::string& folder) {
    const std::string damaged = folder + "/damaged.png";
    std::ofstream(damaged) << "\x89PNG\r\n\x1a\nand no more";
    CHECK_EQ(make({"Martin 1\n\n", damaged}).no, "That picture can't be read.");
    CHECK_EQ(make({"Martin 1\n\n", folder + "/gone.png"}).no, "That picture can't be read.");
    CHECK_EQ(make({"Martin 1\n\n", folder}).no, "That picture can't be read.");
    CHECK_EQ(make({"PD 240\n\n", ""}).no, "That picture can't be read.");
    CHECK_EQ(make({"", ""}).no, "That picture can't be read.");
    // Words that are far too long, or have letters that can't be drawn, are cut and not a crash.
    CHECK_EQ(make({"Robot 36\n" + std::string(3000, 'W') + "\n\xc3\xa9\xff", ""}).waves.size(), 1u);
}

// A second press takes the first one's place, and only that is answered.
void changed_their_mind() {
    Loop loop;
    SstvSender sender(loop);
    std::vector<std::string> made;
    for (const char* words : {"ONE", "TWO"})
        sender.make(
            {std::string("Robot 36\n") + words + "\n", ""},
            [&](std::vector<Wave> w) { made.push_back(w[0].text); },
            [](const std::string&) { CHECK(false); });
    CHECK(wait_for(loop, 30'000, [&] { return !made.empty(); }));
    wait_for(loop, 100);
    CHECK(made == std::vector<std::string>{"TWO"});
}
}  // namespace

int main() {
    const std::string folder = fs::temp_directory_path() / ("sender-" + std::to_string(getpid()));
    fs::create_directories(folder);
    const std::string file = folder + "/a.png";
    Raster r(640, 400);
    for (int y = 0; y < r.h; ++y)
        for (int x = 0; x < r.w; ++x) {
            r.at(x, y)[0] = static_cast<uint8_t>(x * 255 / r.w);
            r.at(x, y)[1] = static_cast<uint8_t>(y * 255 / r.h);
            r.at(x, y)[2] = 120;
        }
    std::ofstream(file, std::ios::binary) << png_of(r);
    // The kinds' own lengths, and the 0.91 s that say which kind comes.
    there_and_back("Martin 1", 114.29 + 0.91, file, 27);
    there_and_back("Scottie 1", 109.62 + 0.91, file, 27);
    there_and_back("Robot 36", 36.0 + 0.91, "", 20);
    what_is_refused(folder);
    changed_their_mind();
    fs::remove_all(folder);
    return checks_failed();
}
