// Pictures cut short, without their beginning, one after the other, and what isn't a picture at all.
#include "check.hpp"
#include "heard_sstv.hpp"

using namespace ox::digital;

namespace {
void cut_short() {
    Listening l;
    Samples s = sent("Martin 2");
    s.resize(s.size() * 6 / 10);
    l.hear(s);
    l.hear(noise(20, 0.05f));
    const auto got = l.ended();
    if (!CHECK_EQ(got.size(), 1u)) return;
    CHECK(!got[0].complete);
    const int came = got[0].picture.h * 55 / 100;
    CHECK(alike(got[0].picture, came) > 20);
    // Below the last line it is black, and not noise.
    const auto& dots = got[0].picture.dots;
    CHECK(std::all_of(dots.end() - got[0].picture.w * 3 * 60, dots.end(), [](uint8_t v) { return v < 4; }));
}

void one_after_the_other() {
    Listening l;
    l.hear(sent("Robot 36"));
    Samples broken = sent("Robot 36");
    broken.resize(broken.size() / 3);
    l.hear(broken);  // and this station begins again
    l.hear(sent("Robot 36"));
    l.hear(noise(20, 0.003f));
    const auto got = l.ended();
    if (!CHECK_EQ(got.size(), 3u)) return;
    CHECK(got[0].complete && !got[1].complete && got[2].complete);
    CHECK(alike(got[2].picture, got[2].picture.h) > 20);
    CHECK(got[0].number < got[1].number && got[1].number < got[2].number);
}

// Nothing of the header but noise, and the beginning is missing.
void joined_late() {
    Samples s = sent("Martin 2");
    s.erase(s.begin(), s.begin() + 20 * rate);
    {
        Listening l;
        l.hear(in_noise(s, 10));
        l.hear(noise(12, 0.1f));
        const auto got = l.ended();
        if (CHECK_EQ(got.size(), 1u)) {
            CHECK(got[0].kind == "Martin 2" || got[0].kind == "Martin 4");  // the same lines
            CHECK(!got[0].complete);
        }
    }
    {
        // By hand it begins sooner.
        Listening l;
        const Samples first(s.begin(), s.begin() + 4 * rate + rate / 2);
        l.hear(first);
        CHECK(l.all.empty());
        l.finder.start_now();
        l.hear(Samples(s.begin() + std::ssize(first), s.begin() + 14 * rate));
        CHECK(!l.all.empty() && !l.all[0].ended);
        const size_t before = l.all.size();
        l.finder.start_now();  // one is coming in: nothing happens
        l.hear(noise(0.4, 0.01f));
        CHECK_EQ(l.nothing, 0);
        l.finder.moved();
        CHECK(l.all.size() == before + 1 && l.all.back().ended && !l.all.back().complete);
        // Forgotten: the rest of it is on another frequency.
        l.hear(noise(3, 0.01f));
        CHECK_EQ(l.all.size(), before + 1);
    }
}

void damaged_header() {
    Samples s = sent("Robot 36");
    // Two of the header's bits are covered by a loud tone.
    const Samples loud = tone(0.06, 1700, 1.5f);
    for (size_t i = 0; i < loud.size(); ++i) s[static_cast<size_t>(0.70 * rate) + i] += loud[i];
    Listening l;
    l.hear(noise(1, 0.01f));
    l.hear(s);
    l.hear(noise(3, 0.01f));
    const auto got = l.ended();
    if (!CHECK_EQ(got.size(), 1u)) return;
    CHECK_EQ(got[0].kind, "Robot 36");
    CHECK(got[0].complete);
}

void no_pictures() {
    std::vector<std::pair<std::string, Samples>> all = nasty(20);
    all.emplace_back("noise", noise(90, 0.2f));
    all.emplace_back("babble", babble(240));
    Samples morse;
    for (int i = 0; i < 160; ++i) {
        append(morse, tone(i % 3 ? 0.06 : 0.18, 1200));  // on the very frequency of the lines
        append(morse, silence(i % 5 ? 0.06 : 0.18));
    }
    all.emplace_back("Morse", morse);
    for (const auto& [what, sound] : all) {
        Listening l;
        l.hear(sound);
        l.finder.moved();
        if (!l.ended().empty()) std::fprintf(stderr, "A picture out of %s\n", what.c_str());
        CHECK(l.ended().empty());
        // And it still hears one after that.
        if (what != "not numbers") continue;
        l.hear(sent("Robot 36"));
        l.hear(noise(2, 0.003f));
        CHECK_EQ(l.ended().size(), 1u);
    }
    Listening l;
    l.hear(noise(16, 0.1f));
    l.finder.start_now();
    l.hear(noise(14, 0.1f));
    CHECK_EQ(l.nothing, 0);
    l.hear(noise(3, 0.1f));
    CHECK_EQ(l.nothing, 1);
    l.hear(noise(20, 0.1f));
    CHECK_EQ(l.nothing, 1);
}
}  // namespace

int main() {
    cut_short();
    one_after_the_other();
    joined_late();
    damaged_header();
    no_pictures();
    return checks_failed();
}
