// Whole pictures of four kinds, sent by our own sender: with a bad clock, off the frequency and in noise.
#include "check.hpp"
#include "heard_sstv.hpp"

using namespace ox::digital;

namespace {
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
}  // namespace

int main() {
    whole("Robot 36", 24);
    whole("Martin 2", 24, 300);    // a clock 300 ppm off: it would lean by 8 dots
    whole("PD50", 22, -200, -90);  // and the radio 90 Hz beside it
    whole("Scottie 2", 17, 0, 0, 6);
    return checks_failed();
}
