// The reader and the sender of FT8, FT4, FT2 and WSPR with a program in place of wsjt-codec that is slow,
// hangs, crashes and talks nonsense when it's told to.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "check.hpp"
#include "digital/turns/wsjt_reader.hpp"
#include "digital/turns/wsjt_sender.hpp"
#include "levels.hpp"
#include "until.hpp"

using namespace ox::digital;
using ox::Loop, ox::wait_for;

namespace {
constexpr double day = 20'820 * 86400.0;
const WsjtMode ft8{.name = "FT8", .turn_s = 15, .wanted_s = 14.4, .looks = {2}, .hangs_s = 1};
const WsjtMode ft4{.name = "FT4", .turn_s = 7.5, .wanted_s = 6.048, .looks = {1, 3}, .hangs_s = 1};
const WsjtMode ft2{.name = "FT4",
                   .turn_s = 3.75,
                   .wanted_s = 3.024,
                   .looks = {1, 3},
                   .later_s = 0.35,
                   .slower = 2,
                   .hangs_s = 1};
const WsjtMode wspr{.name = "WSPR",
                    .turn_s = 120,
                    .wanted_s = 114,
                    .looks = {3},
                    .step_s = 0.63,
                    .cores = 3,
                    .low_hz = 1400,
                    .high_hz = 1600};

struct Bench {
    Loop loop;
    Clock clock;
    std::vector<Row> rows;
    std::vector<Effort> efforts;
    std::vector<bool> reading;
    WsjtMode mode;
    std::unique_ptr<Reader> reader;

    explicit Bench(const WsjtMode& m, int slow_ms = 0) : mode(m) {
        setenv("OX62_SLOW_MS", std::to_string(slow_ms).c_str(), 1);
        reader = wsjt_reader(start(), m);
        wait_for(loop, 100);  // until it runs, as nobody hears a turn from its very beginning
    }
    Start start() {
        Finds f;
        f.row = [this](const Row& r) { rows.push_back(r); };
        f.effort = [this](const Effort& e) { efforts.push_back(e); };
        f.reading = [this](bool on) { reading.push_back(on); };
        return {loop, clock, "", {"Q0ABC", "IO91WM", ""}, 1500, false, f};
    }
    // The first sample says how loud it is, for the pretend codec, and the rest of the turn is quiet.
    void turn(int number, int level, double s = 0, double from_s = 0) {
        std::vector<float> sound(static_cast<size_t>((s ? s : mode.turn_s) * rate));
        sound[0] = static_cast<float>(level) / 32767;
        for (auto at = static_cast<size_t>(from_s * rate); at < sound.size(); at += 240)
            reader->hear({day + number * mode.turn_s + static_cast<double>(at) / rate, false,
                          std::span(sound).subspan(at, std::min<size_t>(240, sound.size() - at))});
    }
    bool got(size_t n, int limit_ms = 3000) {
        return wait_for(loop, limit_ms, [&] { return rows.size() >= n; });
    }
    std::vector<std::string> texts() const {
        std::vector<std::string> t;
        for (const Row& r : rows) t.push_back(r.text);
        return t;
    }
};
using Texts = std::vector<std::string>;

bool same(const Texts& got, const Texts& want) {
    if (got == want) return true;
    for (const auto& t : got) std::fprintf(stderr, "    got: %s\n", t.c_str());
    return false;
}

void test_ft8() {
    Bench b(ft8);
    for (int i = 0; i < 3; ++i) {
        b.turn(i, 100 + i);
        CHECK(b.got(static_cast<size_t>(i) + 1));
    }
    const Texts want = {"L100 D2 N172800 Q0ABC", "L101 D2 N172800 Q0ABC", "L102 D2 N172800 Q0ABC"};
    if (!CHECK(same(b.texts(), want))) return;
    CHECK_EQ(b.rows[1].time, day + 15);
    CHECK_EQ(b.rows[1].hz, 1000.0f);
    CHECK_EQ(b.rows[1].snr_db, -12.0f);
    CHECK_EQ(b.rows[1].late_s, 0.4f);
    CHECK(b.rows[1].sure);
    CHECK(wait_for(b.loop, 1000, [&] { return b.reading.size() == 6; }));
    CHECK(b.reading == std::vector<bool>({true, false, true, false, true, false}));
    if (!CHECK_EQ(b.efforts.size(), 3u)) return;
    CHECK_EQ(b.efforts[2].turn_time, day + 30);
    CHECK(std::abs(b.efforts[2].sound_s - 14.4) < 0.01);
    CHECK_EQ(b.efforts[2].messages, 1);
    CHECK_EQ(b.efforts[2].cores, 1);
}

void test_two_looks() {
    Bench b(ft4);
    b.turn(0, 7);
    CHECK(b.got(3));
    b.turn(1, 8);
    CHECK(b.got(6));
    wait_for(b.loop, 100);
    // The other look has the same sound, and what the first one found doesn't come again before the next
    // turn.
    CHECK(same(b.texts(), {"L7 D1 N72576 Q0ABC", "CQ Q9XYZ IO91", "L7 D3 N72576 Q0ABC", "L8 D1 N72576 Q0ABC",
                           "CQ Q9XYZ IO91", "L8 D3 N72576 Q0ABC"}));
    CHECK_EQ(b.rows[1].time, day);
    CHECK_EQ(b.rows[4].time, day + 7.5);
    CHECK_EQ(b.efforts.size(), 4u);
}

void test_ft2() {
    Bench b(ft2);
    b.turn(3, 9, 3.2);
    CHECK(wait_for(b.loop, 1000, [&] { return b.efforts.size() == 1; }));
    b.turn(3, 9, 0, 3.2);
    CHECK(b.got(3));
    // The first sample of a turn is stretched like the others, so it doesn't come out as it went in.
    CHECK(b.rows[0].text.ends_with(" D1 N72576 Q0ABC"));
    CHECK_EQ(b.rows[0].time, day + 3 * 3.75);
    CHECK_EQ(b.rows[0].hz, 2000.0f);
    CHECK_EQ(b.rows[0].late_s, 0.2f);
    CHECK(wait_for(b.loop, 1000, [&] { return b.efforts.size() == 2; }));
    CHECK(std::abs(b.efforts.at(0).sound_s - 3.024) < 0.01);
    // The second look begins later in the turn, so the first sample isn't in it, and all of its times are
    // later.
    CHECK(std::abs(b.efforts.at(1).sound_s - 3.374) < 0.01);
    CHECK_EQ(b.rows[2].text, "L0 D3 N72576 Q0ABC");
    CHECK_EQ(b.rows[2].late_s, 0.55f);
}

void test_wspr() {
    Bench b(wspr);
    b.turn(0, 5);
    CHECK(b.got(1));
    CHECK_EQ(b.rows[0].text, "Q0ABC IO91 23");
    CHECK_EQ(b.rows[0].hz, 1512.3f);
    CHECK_EQ(b.rows[0].drift_hz, 1.0f);  // it says 2 Hz in two minutes
    CHECK(wait_for(b.loop, 1000, [&] { return !b.efforts.empty(); }));
    CHECK_EQ(b.efforts[0].cores, 3);
    CHECK(std::abs(b.efforts[0].sound_s - 114) < 0.1);
    // On a busy radio a full band takes longer than a minute, and nothing is said until the end.
    CHECK(wspr.hangs_s > wspr.turn_s);
}

// Slower than the turns come. Whatever was begun is read to its end and comes out as it's found.
void test_falling_behind() {
    Bench b(ft8, 150);
    for (int i = 0; i < 6; ++i) b.turn(i, i + 1);  // none is silent, as those don't count
    CHECK(b.got(4));
    wait_for(b.loop, 400);
    CHECK(same(b.texts(),
               {"L1 D2 N172800 Q0ABC", "L2 D2 N172800 Q0ABC", "L3 D1 N172800 Q0ABC", "L4 D1 N172800 Q0ABC"}));
    for (size_t i = 0; i < b.rows.size(); ++i) CHECK_EQ(b.rows[i].time, day + 15 * static_cast<double>(i));
    // Once it has caught up, everything is as before.
    b.turn(6, 7);
    CHECK(b.got(5));
    CHECK_EQ(b.rows.back().text, "L7 D2 N172800 Q0ABC");

    Bench two(ft4, 100);
    for (int i = 0; i < 4; ++i) two.turn(i, i + 1);
    CHECK(wait_for(two.loop, 3000, [&] { return two.efforts.size() == 6; }));
    int second_looks = 0;
    for (const Row& r : two.rows) second_looks += r.text.find(" D3 ") != std::string::npos;
    CHECK_EQ(second_looks, 2);
}

void test_failing() {
    for (const int level : {crashes, hangs}) {
        Bench b(ft8);
        b.reader->talking_to("Q9XYZ");
        b.turn(0, 1);
        CHECK(b.got(1));
        b.turn(1, level);
        CHECK(wait_for(b.loop, 1000, [&] { return b.reading.size() >= 3; }));
        CHECK(b.reading.back());
        // It's gone, so nothing is being read, and what comes meanwhile is lost. Then it goes on.
        CHECK(wait_for(b.loop, 5000, [&] { return !b.reading.back(); }));
        wait_for(b.loop, 200);
        b.turn(3, 3);
        CHECK(b.got(2, 5000));
        CHECK_EQ(b.rows.back().text, "L3 D2 N172800 Q0ABC Q9XYZ");  // it was told everything again
        CHECK_EQ(b.rows.back().time, day + 45);
    }
}

void test_nonsense() {
    Bench b(ft8);
    b.turn(0, talks_nonsense);
    CHECK(b.got(1));
    b.turn(1, is_not_sure);
    CHECK(b.got(2));
    b.turn(2, 2);
    CHECK(b.got(3));
    CHECK(same(b.texts(), {"L3000 D2 N172800 Q0ABC", "L4000 D2 N172800 Q0ABC", "L2 D2 N172800 Q0ABC"}));
    CHECK(!b.rows[1].sure);
    CHECK(b.rows[2].sure);
}

void test_moving() {
    Bench b(ft8, 100);
    b.turn(0, 1);
    b.reader->moved();  // what is being read is somebody else's now
    b.turn(1, 2, 5);
    b.reader->moved();
    b.turn(2, 3);
    CHECK(b.got(1));
    wait_for(b.loop, 300);
    CHECK(same(b.texts(), {"L3 D2 N172800 Q0ABC"}));
    // Gone in the middle of its work, nothing comes any more.
    b.turn(3, 4);
    wait_for(b.loop, 30);
    b.reader.reset();
    wait_for(b.loop, 300);
    CHECK_EQ(b.rows.size(), 1u);
}

void test_without_the_program() {
    const std::string folder = getenv("OX62_DECODERS");
    setenv("OX62_DECODERS", "/nowhere", 1);
    Bench b(ft8);
    b.turn(0, 1);
    wait_for(b.loop, 300);
    CHECK(b.rows.empty());
    setenv("OX62_DECODERS", folder.c_str(), 1);
    wait_for(b.loop, 1300);
    b.turn(1, 2);
    CHECK(b.got(1));
}

// ---- Sending

struct Asker {
    std::vector<Wave> waves;
    std::string no;
    int answers = 0;
    void ask(Sender& sender, const std::string& text) {
        waves.clear();
        no.clear();
        sender.make(
            {text, ""},
            [this](std::vector<Wave> w) {
                waves = std::move(w);
                ++answers;
            },
            [this](const std::string& why) {
                no = why;
                ++answers;
            });
    }
};

void test_sending() {
    Bench b(ft8);
    const auto sender = wsjt_sender(b.start(), "FT8");
    const auto twice = wsjt_sender(b.start(), "FT4", 2);
    Asker a;
    const auto answered = [&](int n) { return wait_for(b.loop, 8000, [&] { return a.answers == n; }); };
    a.ask(*sender, "CQ Q0ABC IO91");
    CHECK(answered(1));
    if (CHECK_EQ(a.waves.size(), 1u) && CHECK_EQ(a.waves[0].samples.size(), 600u)) {
        const auto& s = a.waves[0].samples;
        CHECK_EQ(a.waves[0].text, "CQ Q0ABC IO91");
        CHECK(std::abs(s[300] - 10000 / 32768.0f) < 1e-6 && s[301] == 0 && s[302] == -s[300]);
        CHECK(s[0] == 0 && std::abs(s.back()) < 0.001);  // no click
    }
    a.ask(*twice, "CQ Q0ABC IO91");
    CHECK(answered(2));
    CHECK(a.waves.size() == 1 && a.waves[0].samples.size() == 300);

    // What would go out as something else doesn't go out.
    a.ask(*sender, "Q9XYZ Q0ABC HELLO THERE");
    CHECK(answered(3));
    CHECK_EQ(a.no, "\"Q9XYZ Q0ABC HELLO THERE\" can't be sent in this mode.");
    a.ask(*sender, "NO SUCH THING");
    CHECK(answered(4));
    CHECK(a.no.ends_with("can't be sent in this mode."));
    a.ask(*sender, "cq  <q0abc>");  // the same in other words
    CHECK(answered(5));
    CHECK(a.no.empty());
    a.ask(*sender, "HALF A LETTER \xc3");
    CHECK(answered(6));

    // Only the last one is wanted.
    a.ask(*sender, "CQ Q0ABC IO91");
    a.ask(*sender, "CQ Q0ABC IO92");
    CHECK(answered(7));
    wait_for(b.loop, 200);
    CHECK_EQ(a.answers, 7);
    CHECK(a.waves.size() == 1 && a.waves[0].text == "CQ Q0ABC IO92");
}

void test_sending_fails() {
    Bench b(ft8);
    const auto one = wsjt_sender(b.start(), "FT8"), other = wsjt_sender(b.start(), "FT8");
    Asker crash, hang;
    crash.ask(*one, "CQ CRASH");
    hang.ask(*other, "CQ HANG");
    CHECK(wait_for(b.loop, 12'000, [&] { return crash.answers && hang.answers; }));
    CHECK_EQ(crash.no, "The sound for it couldn't be made. Try again.");
    CHECK_EQ(hang.no, crash.no);
    crash.ask(*one, "CQ Q0ABC IO91");
    CHECK(wait_for(b.loop, 8000, [&] { return crash.answers == 2; }));
    CHECK_EQ(crash.waves.size(), 1u);
}
}  // namespace

int main() {
    test_ft8();
    test_two_looks();
    test_ft2();
    test_wspr();
    test_falling_behind();
    test_failing();
    test_nonsense();
    test_moving();
    test_without_the_program();
    test_sending();
    test_sending_fails();
    return checks_failed();
}
