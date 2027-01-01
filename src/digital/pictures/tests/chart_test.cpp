// Weather charts as they come in: off the frequency, in noise, cut short and damaged, and what isn't one.
#include "check.hpp"
#include "heard_chart.hpp"

using namespace ox;
using namespace ox::digital;

namespace {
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

// A real station's stop tone begins anywhere in a line, and not where ours does.
void ends_anywhere() {
    for (int i = 0; i < 12; ++i) {
        Samples s = sent_chart({.lines = 60});
        const auto tone = s.end() - 12 * rate;
        s.erase(tone - i * rate / 24, tone);
        s.insert(s.begin(), static_cast<size_t>(i * 7 % 12 * rate / 24), 0.0f);
        Heard h = hear(s, false, false);
        if (!CHECK_EQ(h.ended.size(), 1u)) return;
        const Chart c = finish_chart(std::move(h.ended[0].sound), go_on);
        CHECK(c.stopped || !std::printf("The end wasn't found, %d / 24 s\n", i));
        CHECK(c.picture.h <= 61);
    }
}

// What is written on a chart isn't a stop tone, however much its letters look like one.
void words_are_no_end() {
    Heard h = hear(sent_chart({.lines = 200, .words = true}));
    if (!CHECK_EQ(h.ended.size(), 1u)) return;
    const Chart c = finish_chart(std::move(h.ended[0].sound), go_on);
    CHECK(c.whole_beginning && c.stopped);
    CHECK(std::abs(c.picture.h - 200) <= 2 || !std::printf("It ended after %d lines\n", c.picture.h));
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
    ends_anywhere();
    words_are_no_end();
    one_after_the_other();
    no_charts();
    damaged_ones();
    return checks_failed();
}
