// Weather charts: sent by ourselves with a clock that is far off, off the frequency, in noise and cut short,
// and read again.
#include <cstdio>
#include <string>
#include <vector>

#include "check.hpp"
#include "digital/pictures/chart_finder.hpp"
#include "digital/pictures/charts.hpp"
#include "digital/pictures/plain.hpp"
#include "made_chart.hpp"

using namespace ox;
using namespace ox::digital;

namespace {
const auto go_on = [] { return false; };

struct Heard {
    std::vector<ChartNow> all, ended;
};

Heard hear(const Samples& s, bool under_way = false, bool to_an_end = true) {
    Heard out;
    ChartFinder finder(under_way,
                       [&](ChartNow now) { (now.ended ? out.ended : out.all).push_back(std::move(now)); });
    in_pieces(s, 1000, [&](double time, auto piece) { finder.hear(time, plain(piece)); });
    if (to_an_end) finder.end();
    return out;
}

// Received in one go, and drawn again from its sound.
Chart received(const std::string& what, const MadeChart& made, double snr_db = 100, double from_s = 0) {
    Samples s = sent_chart(made);
    s.erase(s.begin(), s.begin() + static_cast<int64_t>(from_s * rate));
    if (snr_db < 50) s = in_noise(std::move(s), snr_db);
    Heard h = hear(s, from_s > 0, false);
    if (!CHECK_EQ(h.ended.size(), 1u)) return {};
    Chart c = finish_chart(std::move(h.ended[0].sound), go_on);
    std::printf("%s: %d lines, clock %+.0f ppm, %+.0f Hz, grain %.1f, mark %d\n", what.c_str(), c.picture.h,
                c.clock_ppm, c.tuned_off_hz, static_cast<double>(c.grain), mark_of(c.grain));
    return c;
}

void whole_ones() {
    const Chart c = received("As it should be", {});
    CHECK(c.whole_beginning && c.stopped && c.side_known);
    CHECK_EQ(c.picture.w, chart_width);
    CHECK(std::abs(c.picture.h - 300) <= 2);
    CHECK(std::abs(c.clock_ppm) < 20);
    CHECK(like_the_chart(c.picture) > 0.9);
    CHECK(mark_of(c.grain) >= 70);

    const Chart off = received("60 Hz off, in noise", {.ppm = -35, .off_hz = 60}, 12);
    CHECK(std::abs(off.tuned_off_hz - 60) < 6);
    CHECK(like_the_chart(off.picture) > 0.8);
    CHECK(mark_of(off.grain) < mark_of(c.grain));
}

// A chart from a sound card whose clock is far off leans so much that it can't be read.
void clocks_far_off() {
    for (const double ppm : {1800.0, -1800.0, 900.0}) {
        const Chart c = received("Clock " + std::to_string(static_cast<int>(ppm)), {.ppm = ppm});
        CHECK(std::abs(std::abs(c.clock_ppm) - std::abs(ppm)) < 15);
        CHECK(like_the_chart(c.picture) > 0.88);
        CHECK(c.whole_beginning && c.stopped);
        const Chart late = received("The same, joined late", {.ppm = ppm}, 100, 45);
        CHECK(std::abs(std::abs(late.clock_ppm) - std::abs(ppm)) < 15);
        CHECK(!late.whole_beginning && late.stopped);
        CHECK(like_the_chart(late.picture, 40) > 0.85);
    }
}

void while_it_comes_in() {
    const Samples s = sent_chart({});
    const Heard h = hear(s);
    CHECK(h.all.size() >= 8);
    for (size_t i = 1; i < h.all.size(); ++i) CHECK(h.all[i].picture.h > h.all[i - 1].picture.h);
    CHECK(h.all.size() && h.all[0].picture.h <= 25);
    CHECK_EQ(h.ended.size(), 1u);

    // The radio goes elsewhere in the middle: what is there is one chart, and nothing of it is in the next.
    ChartFinder finder(false, [](const ChartNow&) {});
    Heard two;
    ChartFinder moving(false,
                       [&](ChartNow now) { (now.ended ? two.ended : two.all).push_back(std::move(now)); });
    in_pieces(Samples(s.begin(), s.begin() + 120 * rate), 0,
              [&](double t, auto piece) { moving.hear(t, piece); });
    moving.moved();
    CHECK_EQ(two.ended.size(), 1u);
    in_pieces(noise(30, 0.1f), 200, [&](double t, auto piece) { moving.hear(t, piece); });
    moving.end();
    CHECK_EQ(two.ended.size(), 1u);
}

// The stop tone of the first is lost in a fade, so only the next start ends it.
void one_after_the_other() {
    Samples s = sent_chart({.lines = 160, .stop = false});
    append(s, noise(6, 0.05f));
    append(s, sent_chart({.lines = 200}));
    Heard h = hear(s);
    if (!CHECK_EQ(h.ended.size(), 2u)) return;
    CHECK(h.ended[0].number != h.ended[1].number);
    const Chart first = finish_chart(std::move(h.ended[0].sound), go_on);
    const Chart second = finish_chart(std::move(h.ended[1].sound), go_on);
    CHECK(!first.stopped && second.stopped);
    CHECK(first.picture.h >= 155 && first.picture.h <= 180);
    CHECK(second.whole_beginning && std::abs(second.picture.h - 200) <= 2);
    CHECK(like_the_chart(second.picture) > 0.88);
}

void no_charts() {
    auto all = nasty(40);
    all.emplace_back("noise", noise(60, 0.2f));
    all.emplace_back("speech", babble(60));
    for (const auto& [what, s] : all) {
        const Heard h = hear(s);
        if (!h.ended.empty() || !h.all.empty()) std::printf("%s was taken for a chart\n", what.c_str());
        CHECK(h.ended.empty() && h.all.empty());
        // Joined, all of it is drawn at first. At the end it turns out that nothing was there.
        Heard joined = hear(s, true);
        for (ChartNow& c : joined.ended) {
            const Chart done = finish_chart(std::move(c.sound), go_on);
            if (what == "noise" || what == "silence" || what == "speech") CHECK_EQ(done.picture.h, 0);
        }
    }
    CHECK_EQ(finish_chart({}, go_on).picture.h, 0);
    CHECK_EQ(finish_chart(std::vector<int16_t>(9), go_on).picture.h, 0);
}

// A chart with holes, bursts and jumps in it, and one that is all beginning.
void damaged_ones() {
    Samples s = sent_chart({.lines = 200});
    std::mt19937 random(3);
    for (int i = 0; i < 40; ++i) {
        const size_t at = random() % (s.size() - 6000);
        for (size_t k = 0; k < 200 + random() % 5000; ++k)
            s[at + k] = i % 4 == 0 ? NAN : i % 4 == 1 ? 0.0f : i % 4 == 2 ? 5.0f : -s[at + k];
    }
    s.erase(s.begin() + 70 * rate, s.begin() + 71 * rate + 77);
    Heard h = hear(s);
    if (CHECK_EQ(h.ended.size(), 1u)) CHECK(finish_chart(std::move(h.ended[0].sound), go_on).picture.h > 150);
    Heard only = hear(sent_chart({.lines = 0, .stop = false}));
    for (ChartNow& c : only.ended) finish_chart(std::move(c.sound), go_on);

    // It gives up at once when it's asked to.
    Heard again = hear(sent_chart({.lines = 200}));
    int asked = 0;
    if (CHECK_EQ(again.ended.size(), 1u))
        CHECK_EQ(finish_chart(std::move(again.ended[0].sound), [&] { return ++asked > 3; }).picture.h, 0);
    CHECK_EQ(asked, 4);
}

void marks() {
    CHECK_EQ(mark_of(0), 100);
    CHECK_EQ(mark_of(7), 70);
    CHECK_EQ(mark_of(14), 30);
    CHECK_EQ(mark_of(19), 0);
    CHECK_EQ(mark_of(300), 0);
}
}  // namespace

int main() {
    marks();
    whole_ones();
    while_it_comes_in();
    one_after_the_other();
    clocks_far_off();
    no_charts();
    damaged_ones();
    return checks_failed();
}
