// Pictures sent by our own sender and by one with a bad clock, through noise, cut short, without their
// beginning, one after the other, and what isn't a picture at all.
#include "check.hpp"
#include "digital/pictures/sstv_finder.hpp"
#include "made_sound.hpp"

using namespace ox::digital;

namespace {
const sstv_mode* mode_of(const std::string& name) {
    for (int i = 0; i < sstv_mode_count(); ++i)
        if (name == sstv_mode_at(i)->name) return sstv_mode_at(i);
    return nullptr;
}

// Smooth colours with two shapes that have edges.
Raster landscape(int w, int h) {
    Raster out(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* dot = out.at(x, y);
            dot[0] = static_cast<uint8_t>(40 + 170 * x / w);
            dot[1] = static_cast<uint8_t>(200 - 150 * y / h);
            dot[2] = static_cast<uint8_t>(90 + 60 * (x + y) / (w + h));
            const bool house = x > w / 4 && x < w / 2 && y > h / 3 && y < 3 * h / 4;
            if (house) dot[0] = 210, dot[1] = 60, dot[2] = 50;
        }
    return out;
}

Samples sent(const std::string& kind, double clock_ppm = 0) {
    const sstv_mode* m = mode_of(kind);
    Raster r = landscape(m->width, m->height);
    const image in{r.w, r.h, r.dots.data()};
    long n = 0;
    float* s = sstv_encode(m, &in, rate, clock_ppm, &n);
    Samples out(s, s + n);
    std::free(s);
    for (float& x : out) x *= 0.3f;
    return out;
}

// Moves all frequencies, as a radio does that is tuned beside it.
Samples shifted(const Samples& s, double hz) {
    // Good enough here: the picture before the shift is one frequency at a time, so a Hilbert filter of 101
    // taps gives its other half.
    constexpr int half = 50;
    Samples out(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        double q = 0;
        for (int k = -half; k <= half; ++k) {
            if (k % 2 == 0) continue;
            const auto at = static_cast<int64_t>(i) - k;
            if (at < 0 || at >= std::ssize(s)) continue;
            q += s[static_cast<size_t>(at)] * 2 / (M_PI * k) * (0.54 + 0.46 * std::cos(M_PI * k / half));
        }
        const double a = 2 * M_PI * hz * static_cast<double>(i) / rate;
        out[i] = static_cast<float>(s[i] * std::cos(a) - q * std::sin(a));
    }
    return out;
}

// How alike two pictures are, in dB. rows: only the first so many.
double alike(const Raster& got, int rows) {
    const Raster want = landscape(got.w, got.h);
    double sum = 0;
    const size_t n = static_cast<size_t>(rows) * got.w * 3;
    for (size_t i = 0; i < n; ++i) sum += std::pow(got.dots[i] - want.dots[i], 2);
    return 10 * std::log10(255 * 255 / (sum / static_cast<double>(n) + 1e-9));
}

struct Listening {
    std::vector<Drawn> all;
    int nothing = 0;
    SstvFinder finder{[this](Drawn d) { all.push_back(std::move(d)); }, [this] { ++nothing; },
                      [] { return false; }};
    double time = 1000;

    void hear(const Samples& s) {
        in_pieces(s, time, [this](double t, std::span<const float> piece) { finder.hear(t, piece); });
        time += static_cast<double>(s.size()) / rate;
    }
    std::vector<Drawn> ended() const {
        std::vector<Drawn> out;
        for (const Drawn& d : all)
            if (d.ended && !d.none) out.push_back(d);
        return out;
    }
};

void whole(const std::string& kind, double least_db, double clock_ppm = 0, double off_hz = 0,
           double snr_db = 40) {
    std::fprintf(stderr, "%s\n", kind.c_str());
    Listening l;
    l.hear(noise(1.3, 0.003f));
    Samples s = sent(kind, clock_ppm);
    if (off_hz) s = shifted(s, off_hz);
    l.hear(in_noise(s, snr_db));
    l.hear(noise(3, 0.003f));
    const auto got = l.ended();
    if (!CHECK_EQ(got.size(), 1u)) return;
    const Drawn& d = got[0];
    CHECK_EQ(d.kind, kind);
    CHECK(d.complete);
    CHECK_EQ(d.percent, 100);
    CHECK_EQ(d.left_s, 0.0);
    CHECK(std::abs(d.time - (1000 + 1.3 + 0.94)) < 0.05);  // after the header
    const double db = alike(d.picture, d.picture.h);
    std::fprintf(stderr, "  %.1f dB, drawn %zu times\n", db, l.all.size());
    CHECK(db > least_db);
    // It grew on the way: each step has more, and the time left goes down.
    CHECK(l.all.size() > static_cast<size_t>(s.size() / rate / 3));
    for (size_t i = 1; i < l.all.size(); ++i) {
        CHECK_EQ(l.all[i].number, l.all[0].number);
        CHECK(l.all[i].percent >= l.all[i - 1].percent && l.all[i].left_s <= l.all[i - 1].left_s);
        CHECK_EQ(l.all[i].picture.w, d.picture.w);
    }
}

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
    whole("Robot 36", 24);
    whole("Martin 2", 24, 300);    // a clock 300 ppm off: it would lean by 8 dots
    whole("PD50", 22, -200, -90);  // and the radio 90 Hz beside it
    whole("Scottie 2", 17, 0, 0, 6);
    cut_short();
    one_after_the_other();
    joined_late();
    damaged_header();
    no_pictures();
    return checks_failed();
}
