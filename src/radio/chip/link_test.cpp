// The link and the keyer with a chip that writes down what it is told.
#include "link.hpp"

#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <cmath>
#include <filesystem>
#include <fstream>

#include "check.hpp"
#include "common/paths.hpp"
#include "fake_chip.hpp"
#include "keyer.hpp"

using namespace ox;
using namespace ox::chip;
using namespace std::chrono_literals;

namespace ox {
// Only the class with this name can press anything. The real one isn't in this test.
class Sending {
public:
    static void microphone(Keyer& k) { k.microphone(); }
    static void linux_sound(Keyer& k) { k.linux_sound(); }
    static void tune_atu(Keyer& k) { k.tune_atu(); }
    static void morse(Keyer& k, std::vector<MorseStep> s, std::function<void(size_t)> fn) {
        k.morse(std::move(s), std::move(fn));
    }
    static void hold(Keyer& k) { k.hold(); }
};
}  // namespace ox

// Nobody else can: this has to stay false, or the promise that only the Send door leads to the transmitter is
// gone.
template <class K>
concept lets_anyone_press = requires(K k) { k.microphone(); } || requires(K k) { k.linux_sound(); } ||
                            requires(K k) { k.tune_atu(); } || requires(K k) { k.morse({}, {}); } ||
                            requires(K k) { k.hold(); } || requires(K k) { k.press(Press()); };
static_assert(!lets_anyone_press<Keyer>);
// An empty Press is the only one anybody can make.
static_assert(std::is_default_constructible_v<Press> && !std::is_constructible_v<Press, int> &&
              !std::is_constructible_v<Press, uint32_t>);

constexpr uint32_t transmit_bits = 0x4000 | 0x40000 | 0x2000 | 0x8000 | 0x80000;

static BandTable factory() {
    return table_of(a_block());
}
static BandTable shut() {
    return {};
}

struct Rig {
    const std::string copy_path;
    FakeChip chip{paths::run("chip")};
    Loop loop;
    Pins pins{chip.chip_path()};
    Link::Status status;
    int packets = 0, starts = 0;
    chip::Settings settings;
    BandTable table = factory();
    Link link{loop,
              chip.chip_path(),
              chip.stream_path(),
              pins,
              {[this](const Link::Status& s) {
                   const bool came_up = s.up && !status.up;
                   status = s;
                   starts += came_up;
                   if (came_up && answers) set();
                   keyer.chip_says(s);
               },
               [this](const Packet&) { ++packets; }, [] {}},
              copy_path};
    Keyer keyer{loop, link, pins};
    bool answers = true;

    explicit Rig(std::string copy = "") : copy_path(std::move(copy)) {
        settings.watts = 5;
        settings.vfo[0].hz = 14'200'000;
    }
    ~Rig() { link.stop(); }

    uint64_t set() { return link.set(to_words(settings), table); }
    void begin() {
        link.start();
        CHECK(until([this] { return status.up && status.table && chip.word(15) >> 8 == 50; }));
    }
    // When the table may be written: not in the first 3 seconds.
    void begin_long_ago() {
        begin();
        rest(3000ms);
    }
    bool until(const std::function<bool()>& fn, Millis limit = 3000ms) {
        const auto end = Clock::now() + limit;
        while (!fn()) {
            if (Clock::now() > end) return false;
            sd_event_run(loop.raw(), 2000);
        }
        return true;
    }
    void rest(Millis time) {
        until([] { return false; }, time);
    }
};

static bool is_whole(const FakeChip::Event& e) {
    return e.kind == 'W' && e.address == 0 && e.data.size() == 216;
}
static uint32_t word_in(const FakeChip::Event& e, size_t n) {
    uint32_t w = 0;
    for (size_t i = 4; i-- > 0;) w = w << 8 | e.data[n * 4 + i];
    return w;
}

static void the_start() {
    Rig r;
    r.answers = false;
    r.link.start();
    CHECK(r.until([&] { return r.status.up; }));
    CHECK_EQ(r.status.firmware, "1.0.8");
    CHECK(r.status.block && same(*r.status.block, a_block()));
    r.rest(100ms);
    for (const auto& e : r.chip.events()) CHECK(e.kind != 'W');  // nothing before the service said what
    r.table = shut();
    r.set();
    CHECK(r.until([&] { return r.status.table && r.chip.word(15) >> 8 == 50; }, 6000ms));
    std::vector<FakeChip::Event> writes;
    for (const auto& e : r.chip.events())
        if (e.kind == 'W') writes.push_back(e);
    if (!CHECK(writes.size() >= 4)) return;
    CHECK(is_whole(writes[0]));
    CHECK_EQ(word_in(writes[0], 1), 14'200'000u);
    CHECK_EQ(word_in(writes[0], 12) & transmit_bits, 0u);
    CHECK_EQ(word_in(writes[0], 15) >> 8, 0u);  // no power while the table of bands isn't known to be right
    CHECK_EQ(word_in(writes[0], 32), 0u);
    CHECK_EQ(writes[1].address, 32 * 4);
    CHECK_EQ(writes[2].address, 0xfffe);
    bool table_written = false;
    for (const auto& e : writes) {
        table_written |= e.address == 0xf000;
        if (!table_written && is_whole(e)) CHECK_EQ(word_in(e, 15) >> 8, 0u);
        if (!table_written) CHECK(e.address != 15 * 4);
    }
    CHECK(table_written);
    CHECK(r.chip.table() == shut());
}

// The one before may have crashed with the transmitter on, and nobody can say when the chip stopped then.
static void after_a_crash() {
    Rig r;
    r.table = shut();
    const auto began = Clock::now();
    r.link.start();
    CHECK(r.until([&] { return r.chip.table() == shut(); }, 6000ms));
    CHECK(Clock::now() - began >= 2900ms);
    // Only writing the table has to wait. When it's the right one already, it can send at once.
    r.link.stop();
    r.status = {};
    r.link.start();
    CHECK(r.until([&] { return r.status.table == shut() && r.chip.word(15) >> 8 == 50; }, 2500ms));
}

// The whole set comes again and again, and one that gets lost makes no pause of a second.
static void every_second() {
    Rig r;
    r.begin();
    r.rest(3500ms);
    std::optional<Clock::time_point> last;
    int whole = 0;
    for (const auto& e : r.chip.events()) {
        if (!is_whole(e)) continue;
        if (last) CHECK(e.time - *last < 500ms);
        last = e.time;
        ++whole;
    }
    CHECK(whole >= 7);
    CHECK(whole <= 12);  // and not all the time
}

static void only_what_changed() {
    Rig r;
    r.begin();
    const size_t before = r.chip.count();
    r.settings.volume = 41;
    const uint64_t number = r.set();
    CHECK(r.until([&] { return r.link.written() >= number; }, 500ms));
    CHECK_EQ(r.chip.word(14), 41u);
    const auto events = r.chip.events();
    for (size_t i = before; i < events.size(); ++i)
        CHECK(is_whole(events[i]) || (events[i].address == 14 * 4 && events[i].data.size() == 4));
}

// Somebody holds the talk button while the dial goes to where less is allowed, or nothing.
static void power_and_frequency() {
    Rig r;
    r.begin();
    const auto order = [&](int64_t hz, double watts) {
        const size_t before = r.chip.count();
        r.settings.vfo[0].hz = hz;
        r.settings.watts = watts;
        const uint64_t number = r.set();
        CHECK(r.until([&] { return r.link.written() >= number; }, 500ms));
        std::vector<int> written;
        const auto events = r.chip.events();
        for (size_t i = before; i < events.size(); ++i)
            if (events[i].kind == 'W' && !is_whole(events[i])) written.push_back(events[i].address);
        return written;
    };
    CHECK(order(9'650'000, 0) == (std::vector<int>{15 * 4, 4}));
    CHECK(order(14'200'000, 5) == (std::vector<int>{4, 15 * 4}));
}

// Split and XIT share out how far it sends from the dial, and the two are in different words. Between those
// two writes it must not send where nobody wanted it, perhaps outside the band.
static void dial_and_xit_together() {
    Rig r;
    r.begin();
    const auto go = [&](int64_t hz, int xit_hz) {
        r.settings.vfo[0].hz = hz;
        r.settings.xit_hz = xit_hz;
        const uint64_t number = r.set();
        CHECK(r.until([&] { return r.link.written() >= number; }, 500ms));
    };
    const int64_t edge = 14'350'000;
    go(edge - 1600, 1400);
    const size_t from = r.chip.count();
    go(edge, 0);
    go(edge - 1600, 1400);
    go(edge - 1100, 900);
    int64_t hz = edge - 1600;
    int xit = 1400;
    uint32_t power = 50 << 8;
    const auto events = r.chip.events();
    for (size_t i = from; i < events.size(); ++i) {
        const auto& e = events[i];
        if (e.kind != 'W' || e.address >= 216) continue;
        const auto word = [&](size_t n, auto now) {
            if (is_whole(e)) return static_cast<decltype(now)>(word_in(e, n));
            return e.address == static_cast<int>(n) * 4 ? static_cast<decltype(now)>(word_in(e, 0)) : now;
        };
        hz = word(1, hz), xit = word(43, xit), power = word(15, power);
        if (power >> 8) CHECK(hz + xit <= edge);
    }
    CHECK_EQ(hz + xit, edge - 200);
    CHECK_EQ(power >> 8, 50u);
}

// A transfer that fails three times is made good by the whole set, at once.
static void a_bad_line() {
    Rig r;
    r.begin();
    r.chip.fail = 5;
    r.settings.volume = 77;
    r.set();
    CHECK(r.until([&] { return r.chip.word(14) == 77; }, 500ms));
}

// ---- Pressing

// Also when the chip doesn't take the first of them.
static void settings_go_before_a_press(int failures) {
    Rig r;
    r.begin();
    const size_t before = r.chip.count();
    r.chip.fail = failures;
    r.settings.vfo[0].hz = 14'250'000;
    r.settings.watts = 2;
    r.set();
    ox::Sending::microphone(r.keyer);
    CHECK(r.until([&] { return r.chip.sending(); }, 500ms));
    CHECK_EQ(r.chip.word(12), 0x40000u);
    bool tuned = false, power = false, pressed = false;
    const auto events = r.chip.events();
    for (size_t i = before; i < events.size(); ++i) {
        const auto& e = events[i];
        if (e.kind != 'W') continue;
        tuned |= e.address == 4 || (is_whole(e) && word_in(e, 1) == 14'250'000);
        power |= e.address == 60 || (is_whole(e) && word_in(e, 15) >> 8 == 20);
        if (e.address == 48 && !pressed) {
            pressed = true;
            CHECK(tuned && power);
        }
    }
    CHECK(pressed);
    // The bits stay in the set that goes every second.
    r.settings.volume = 3;
    r.set();
    const auto end = Clock::now() + 1300ms;
    while (Clock::now() < end) {
        ox::Sending::hold(r.keyer);
        r.rest(100ms);
        CHECK_EQ(r.chip.word(12), 0x40000u);
    }
    r.keyer.let_go();
    CHECK(r.until([&] { return r.chip.word(12) == 0; }, 60ms));
}

static void linux_sound_and_tuner() {
    Rig r;
    r.settings.atu = true;
    r.begin();
    ox::Sending::linux_sound(r.keyer);
    CHECK(r.until([&] { return r.chip.word(12) == 0x5000; }, 500ms));
    r.keyer.let_go();
    CHECK(r.until([&] { return r.chip.word(12) == 0x1000; }, 60ms));
    r.rest(100ms);
    const size_t before = r.chip.count();
    ox::Sending::tune_atu(r.keyer);
    CHECK(r.until([&] { return r.status.pressed; }, 500ms));
    CHECK_EQ(r.chip.word(12), 0x3000u);
    std::vector<int> order;
    const auto events = r.chip.events();
    for (size_t i = before; i < events.size(); ++i)
        if (events[i].address == 48 || events[i].address == 0xfffe) order.push_back(events[i].address);
    CHECK(order == (std::vector<int>{48, 0xfffe}));
    // While it tunes the chip wants nothing but the set every second.
    r.settings.volume = 9;
    r.set();
    r.rest(100ms);
    for (size_t i = r.chip.count(); i-- > before;) CHECK(events.size() <= i || events[i].address != 14 * 4);
    r.keyer.let_go();
    CHECK(r.until([&] { return r.chip.word(12) == 0x1000; }, 60ms));
}

// The service hangs: nothing holds, so it comes off within about a second, and a late hold never puts it
// back.
static void nobody_holds() {
    Rig r;
    r.begin();
    ox::Sending::linux_sound(r.keyer);
    CHECK(r.until([&] { return r.chip.word(12) == 0x4000; }, 500ms));
    std::this_thread::sleep_for(1300ms);  // the loop stands still meanwhile
    CHECK_EQ(r.chip.word(12), 0u);
    ox::Sending::hold(r.keyer);
    r.rest(300ms);
    CHECK_EQ(r.chip.word(12), 0u);
    CHECK(!r.status.pressed);
}

static void letting_go_on_a_bad_line() {
    Rig r;
    r.begin();
    ox::Sending::microphone(r.keyer);
    CHECK(r.until([&] { return r.chip.sending(); }, 500ms));
    r.chip.fail = 7;
    r.keyer.let_go();
    CHECK(r.until([&] { return r.chip.word(12) == 0; }, 300ms));
}

// The chip can miss a word without anybody knowing. So all of it follows at once, and not when it's due.
static void letting_go_is_said_twice() {
    Rig r;
    r.begin();
    for (int i = 0; i < 5; ++i) {
        ox::Sending::microphone(r.keyer);
        CHECK(r.until([&] { return r.chip.sending(); }, 500ms));
        const size_t before = r.chip.count();
        r.keyer.let_go();
        const auto times = [&] {
            size_t n = 0;
            const auto events = r.chip.events();
            for (size_t e = before; e < events.size(); ++e)
                n += events[e].kind == 'W' && (events[e].address == 48 || is_whole(events[e]));
            return n;
        };
        CHECK(r.until([&] { return times() >= 2; }, 60ms));
        r.rest(70ms);
    }
}

static void a_press_that_fails() {
    Rig r;
    r.begin();
    r.chip.answers = false;
    ox::Sending::microphone(r.keyer);
    r.rest(200ms);
    CHECK(!r.status.pressed);
    r.keyer.let_go();
    r.chip.answers = true;
    r.rest(300ms);
    for (const auto& e : r.chip.events())
        if (is_whole(e)) CHECK_EQ(word_in(e, 12) & transmit_bits, 0u);
    CHECK_EQ(r.chip.word(12), 0u);
}

// ---- The table of bands

static void the_table() {
    Rig r;
    r.begin_long_ago();
    const Block before = a_block();
    r.table = shut();
    r.set();
    const auto asked = Clock::now();
    CHECK(r.until([&] { return r.chip.table() == shut(); }));
    CHECK(Clock::now() - asked >= 450ms);  // not at every step of the knob
    CHECK(r.until([&] { return r.status.table == shut(); }));
    // Read twice just before, and nothing but the switches changed.
    const auto events = r.chip.events();
    int readings = 0;
    for (const auto& e : events) {
        if (e.kind == 'R' && e.address == 0x100) ++readings;
        if (e.kind != 'W') continue;
        if (e.address != 0xf000) {
            if (readings < 2) readings = 0;
            continue;
        }
        CHECK(readings >= 2);
        CHECK_EQ(e.data.size(), 507u);
        Block b;
        std::copy(e.data.begin(), e.data.end(), b.begin());
        CHECK(same_factory(b, before));
    }
}

// Writing it while the chip sends could spoil the calibration.
static void never_while_sending() {
    Rig r;
    r.begin_long_ago();
    r.chip.hand_mic = true;
    CHECK(r.until([&] { return r.chip.sending(); }));
    r.rest(100ms);
    r.table = shut();
    r.set();
    r.rest(1000ms);
    CHECK(r.chip.table() == factory());
    r.chip.hand_mic = false;
    const auto ended = Clock::now();
    CHECK(r.until([&] { return r.chip.table() == shut(); }, 5000ms));
    CHECK(Clock::now() - ended >= 2900ms);

    // Neither while we hold it down and the chip doesn't say that it sends.
    r.chip.starts_sending = false;
    ox::Sending::microphone(r.keyer);
    CHECK(r.until([&] { return r.status.pressed; }, 500ms));
    r.table = factory();
    r.set();
    r.rest(900ms);
    CHECK(r.chip.word(12) != 0 && r.chip.table() == shut());
}

// Somebody presses the talk button after the block was read and before it is written.
static void not_even_just_then() {
    Rig r;
    r.begin_long_ago();
    r.chip.talks_at = 2;
    r.table = shut();
    r.set();
    CHECK(r.until([&] { return r.chip.sending(); }, 6000ms));
    r.rest(1000ms);
    CHECK(r.chip.table() == factory());
    CHECK(r.status.tried != shut());  // so nobody believes that it's done
    r.chip.hand_mic = false;
    const auto ended = Clock::now();
    CHECK(r.until([&] { return r.chip.table() == shut(); }, 5000ms));
    CHECK(Clock::now() - ended >= 2900ms);
    CHECK(r.until([&] { return r.status.table == shut(); }));
}

// Its packets get lost while somebody talks, so nothing says that it sends.
static void nor_when_nobody_can_tell() {
    Rig r;
    r.begin_long_ago();
    r.chip.packets = false;
    r.chip.hand_mic = true;
    r.table = shut();
    r.set();
    r.rest(900ms);
    CHECK(r.chip.table() == factory());
    r.chip.hand_mic = false;
    const auto ended = Clock::now();
    r.rest(50ms);
    r.chip.packets = true;
    CHECK(r.until([&] { return r.chip.table() == shut(); }, 6000ms));
    CHECK(Clock::now() - ended >= 2900ms);
}

// A press waits for the table, and then there is no half second to lose.
static void a_press_waits_for_the_table() {
    Rig r;
    r.table = shut();
    r.link.start();
    CHECK(r.until([&] { return r.status.table == shut(); }, 6000ms));
    r.table = factory();
    r.set();
    ox::Sending::linux_sound(r.keyer);
    CHECK(r.until([&] { return r.chip.word(12) == 0x4000; }, 450ms));
    bool open = false;
    for (const auto& e : r.chip.events()) {
        if (e.kind == 'W' && e.address == 0xf000) open = e.data[285 + 16] == 1;
        if (e.kind == 'W' && e.address == 48) CHECK(open);
    }

    // Just after a transmission the table has to wait, and so does the next press.
    r.rest(100ms);
    r.keyer.let_go();
    CHECK(r.until([&] { return r.chip.word(12) == 0; }, 500ms));
    r.table = shut();
    r.table.on[4] = 1;
    r.set();
    ox::Sending::linux_sound(r.keyer);
    CHECK(r.until(
        [&] {
            ox::Sending::hold(r.keyer);
            const bool pressed = r.chip.word(12) == 0x4000;
            if (pressed) CHECK(r.chip.table() == r.table);
            return pressed;
        },
        4500ms));
}

static void a_wrong_reading() {
    {
        Rig r;
        r.begin_long_ago();
        r.chip.spoil = 1;
        r.table = shut();
        r.set();
        CHECK(r.until([&] { return r.chip.table() == shut(); }));  // another try got it right
    }
    Rig r;
    r.begin_long_ago();
    r.chip.spoil = 1000;
    r.table = shut();
    r.set();
    r.rest(1200ms);
    CHECK(r.chip.table() == factory());
    CHECK(!r.status.table);
    for (const auto& e : r.chip.events()) CHECK(e.kind != 'W' || e.address != 0xf000);
}

// Another firmware may have something else in that place, and then not one byte of it may change.
static void a_block_we_dont_know() {
    for (const size_t at : {280u, 292u, 301u}) {  // the open switch, and the lowest band's two ends
        Rig r;
        Block other = a_block();
        other[at] = 0x77;
        r.chip.replace_block(other);
        r.link.start();
        CHECK(r.until([&] { return r.status.tried.has_value(); }, 6000ms));
        r.rest(300ms);
        CHECK(!r.status.table);
        CHECK(same(r.chip.block(), other));
        for (const auto& e : r.chip.events()) CHECK(e.kind != 'W' || e.address != 0xf000);
    }
}

static void the_chip_doesnt_keep_it() {
    Rig r;
    r.begin_long_ago();
    r.chip.keeps_block = false;
    r.table = shut();
    r.set();
    r.rest(1200ms);
    CHECK(!r.status.table);  // so nobody is told that it's shut
    size_t times = 0;
    for (const auto& e : r.chip.events()) times += e.kind == 'W' && e.address == 0xf000;
    CHECK_EQ(times, 2u);  // and it isn't tried for ever

    // RX only again: the table goes at once now, and the power still goes before it.
    const size_t before = r.chip.count();
    r.table.on[0] = true;
    r.settings.watts = 0;
    r.set();
    r.rest(300ms);
    int power = -1, table = -1;
    const auto events = r.chip.events();
    for (int i = static_cast<int>(before); i < static_cast<int>(events.size()); ++i) {
        const auto& e = events[static_cast<size_t>(i)];
        if (e.kind == 'W' && e.address == 15 * 4 && power < 0) power = i;
        if (e.kind == 'W' && e.address == 0xf000 && table < 0) table = i;
    }
    CHECK(power >= 0 && table >= 0 && power < table);
}

// Its own calibration is in the same block, so one wrong byte is more than a wrong band.
static void a_write_that_spoils() {
    Rig r;
    r.begin_long_ago();
    const auto writes = [&](size_t from) {
        size_t n = 0;
        const auto events = r.chip.events();
        for (size_t i = from; i < events.size(); ++i)
            n += events[i].kind == 'W' && events[i].address == 0xf000;
        return n;
    };
    size_t from = r.chip.count();
    r.chip.spoil_writes = 1;
    r.table = shut();
    r.set();
    CHECK(r.until([&] { return r.status.table == shut(); }, 1500ms));
    CHECK(same_factory(r.chip.block(), a_block()));
    CHECK(!r.status.spoiled);
    CHECK_EQ(writes(from), 2u);

    // Every write goes wrong. Then nothing has any power, also not what the hand microphone sends.
    from = r.chip.count();
    r.chip.spoil_writes = 1000;
    r.table = factory();
    r.set();
    CHECK(r.until([&] { return r.status.spoiled; }));
    r.rest(300ms);
    CHECK_EQ(writes(from), 3u);  // two repairs, and not for ever
    CHECK_EQ(r.chip.word(15) >> 8, 0u);
    CHECK_EQ(r.chip.word(1), 14'200'000u);
    ox::Sending::microphone(r.keyer);
    for (int i = 0; i < 6; ++i) ox::Sending::hold(r.keyer), r.rest(100ms);
    CHECK_EQ(r.chip.word(12) & transmit_bits, 0u);
    r.keyer.let_go();

    // The link begins anew, but the chip was never off: what it says now isn't how Xiegu made it.
    const auto gap = [&] {
        const int before = r.starts;
        r.chip.packets = false;
        r.rest(1200ms);
        r.chip.packets = true;
        CHECK(r.until([&] { return r.starts == before + 1; }));
    };
    gap();
    r.rest(300ms);
    CHECK(r.status.block && same_factory(*r.status.block, a_block()));
    CHECK(r.status.spoiled);
    CHECK_EQ(r.chip.word(15) >> 8, 0u);
    // Switched off and on it's as it was.
    r.chip.spoil_writes = 0;
    r.chip.forget();
    gap();
    CHECK(r.until([&] { return r.status.table == factory() && r.chip.word(15) >> 8 == 50; }, 6000ms));
    CHECK(!r.status.spoiled);
}

// Radio crashes right after a spoiled write, and the one that starts next has to put it right.
static void a_restart_after_a_write_that_spoils() {
    const std::string copy = paths::run("radio/copy");
    for (const bool damaged_copy : {false, true}) {
        Rig r(copy);
        r.begin_long_ago();
        CHECK(r.until([&] { return r.status.table == factory(); }));
        if (damaged_copy) std::ofstream(copy) << "nothing";
        r.link.stop();
        r.chip.spoil_now();
        r.link.start();
        if (damaged_copy) {
            r.rest(500ms);
            CHECK(!same_factory(r.chip.block(), a_block()));  // nobody can know
        } else {
            CHECK(r.until([&] { return same_factory(r.chip.block(), a_block()); }, 6000ms));
            CHECK(r.until([&] { return !r.status.spoiled && r.status.table == factory(); }, 6000ms));
            CHECK(r.status.block && same_factory(*r.status.block, a_block()));
        }
        std::filesystem::remove(copy);
    }
}

// What is written back when that happens has to be right, so one reading isn't enough.
static void the_start_copy_is_read_twice() {
    Rig r;
    r.chip.spoil = 1;
    r.begin();
    CHECK(r.status.block && same(*r.status.block, a_block()));
}

// ---- The chip goes away

static void it_forgot_everything() {
    Rig r;
    r.table = shut();
    r.link.start();
    CHECK(r.until([&] { return r.status.table == shut(); }, 6000ms));
    r.chip.packets = false;
    r.rest(1200ms);
    r.chip.forget();
    r.chip.packets = true;
    CHECK(r.until([&] { return r.chip.word(1) == 14'200'000 && r.chip.table() == shut(); }, 6000ms));
}

static std::atomic<bool> stand_still = false;

static std::vector<pid_t> threads() {
    std::vector<pid_t> all;
    for (const auto& t : std::filesystem::directory_iterator("/proc/self/task"))
        all.push_back(std::stoi(t.path().filename().string()));
    std::sort(all.begin(), all.end());
    return all;
}

static std::vector<pid_t> since(const std::vector<pid_t>& before) {
    std::vector<pid_t> more;
    const auto after = threads();
    std::set_difference(after.begin(), after.end(), before.begin(), before.end(), std::back_inserter(more));
    return more;
}

// The thread stops wherever it is, until stand_still is false again.
static void stop_thread(pid_t thread) {
    struct sigaction act {};
    act.sa_handler = [](int) {
        const timespec moment{0, 5'000'000};
        while (stand_still) ::nanosleep(&moment, nullptr);
    };
    ::sigaction(SIGUSR1, &act, nullptr);
    stand_still = true;
    CHECK(::syscall(SYS_tgkill, ::getpid(), thread, SIGUSR1) == 0);
}

// Our own words don't get out for a while, as when I2C hangs, and its packets never stop. Then the chip
// may have its own table again, which lets the hand microphone send, and nothing would say so.
static void it_forgot_and_said_nothing() {
    Rig r;
    r.table = shut();
    r.table.on[4] = 1;
    const auto before = threads();
    r.link.start();
    const auto ours = since(before);
    if (!CHECK_EQ(ours.size(), 2u)) return;
    CHECK(r.until([&] { return r.status.table == r.table && r.chip.word(15) >> 8 == 50; }, 6000ms));
    r.rest(500ms);
    const size_t from = r.chip.count();
    stop_thread(ours[0]);  // the one that writes was started first
    CHECK(r.until([&] { return r.chip.forgot == 1; }));
    CHECK(r.chip.table() == factory());
    stand_still = false;
    CHECK(r.until([&] { return r.chip.table() == r.table; }, 6000ms));
    CHECK(r.until([&] { return r.status.table == r.table && r.chip.word(15) >> 8 == 50; }));
    CHECK_EQ(r.chip.forgot, 1);
    // No power before its table was right.
    bool right = false;
    const auto events = r.chip.events();
    for (size_t i = from; i < events.size(); ++i) {
        const auto& e = events[i];
        right |= e.kind == 'W' && e.address == 0xf000;
        if (!right && is_whole(e)) CHECK_EQ(word_in(e, 15) >> 8, 0u);
        if (!right && e.kind == 'W') CHECK(e.address != 15 * 4 || !e.data[1]);
    }
    CHECK(right);
}

// It has our table from before, and the settings come after it may have forgotten that.
static void it_forgets_while_we_wait() {
    Rig r;
    r.table = shut();
    r.link.start();
    CHECK(r.until([&] { return r.status.table == shut(); }, 6000ms));
    r.link.stop();
    r.status = {};
    r.answers = false;
    r.link.start();
    CHECK(r.until([&] { return r.status.up; }));
    CHECK(r.until([&] { return r.chip.forgot > 0; }));
    CHECK(r.chip.table() == factory());
    r.set();
    CHECK(r.until([&] { return r.status.table == shut(); }, 6000ms));
    CHECK(r.chip.table() == shut());
}

static void it_never_answers() {
    Rig r;
    r.chip.ready = false;
    r.link.start();
    CHECK(r.until([&] { return r.chip.pin(204) == 1; }, 8000ms));
    CHECK(r.until([&] { return r.chip.pin(204) == 0; }));
    // With the key down it would come out of this in its updater.
    int key = -1;
    for (const auto& e : r.chip.events()) {
        if (e.kind == 'G' && e.address == 203) key = e.data[0];
        if (e.kind == 'G' && e.address == 204) CHECK_EQ(key, 1);
        CHECK(e.kind != 'W');
    }
    r.chip.ready = true;
    CHECK(r.until([&] { return r.status.up; }));
}

// Its packets come, but it takes nothing any more.
static void it_is_deaf() {
    Rig r;
    r.begin();
    ox::Sending::microphone(r.keyer);
    CHECK(r.until([&] { return r.status.pressed; }, 500ms));
    r.chip.answers = false;
    // Somebody turning a knob all the time doesn't hide it.
    CHECK(r.until([&] { return r.set(), !r.status.up; }, 4000ms));
    CHECK(!r.status.pressed && !r.status.table);
    r.chip.answers = true;
    CHECK(r.until([&] { return r.status.up && r.status.table; }, 6000ms));  // 3 s after it last sent
    r.rest(200ms);
    CHECK_EQ(r.chip.word(12), 0u);
}

// System writes the chip's firmware, and this program starts again meanwhile, after a crash. Whatever it says
// to the chip then, and a reset above all, could leave it with half a firmware.
static void the_updater_has_it() {
    Rig r;
    const int fd = ::open(r.chip.stream_path().c_str(), O_RDWR | O_NOCTTY | O_CLOEXEC);
    CHECK(::flock(fd, LOCK_EX) == 0);
    const size_t before = r.chip.count();
    r.link.start();
    r.rest(700ms);
    CHECK_EQ(r.chip.count(), before);
    ::close(fd);
    CHECK(r.until([&] { return r.status.up && r.status.table && r.packets; }));
}

// The chip can miss a command that comes right after its settings, so one is not enough. And should it stay
// on all the same, it's a radio like before.
static void cutting_the_power() {
    Rig r;
    r.begin();
    const size_t before = r.chip.count();
    r.set();
    r.link.cut_the_power();
    const auto told = [&] {
        size_t n = 0;
        const auto events = r.chip.events();
        for (size_t i = before; i < events.size(); ++i)
            n += events[i].kind == 'W' && events[i].address == 0xfffe &&
                 events[i].data == std::vector<uint8_t>{0x09, 0x80};
        return n;
    };
    CHECK(r.until([&] { return told() >= 3; }, 1500ms));
    r.rest(1500ms);
    CHECK_EQ(r.chip.forgot.load(), 0);
    CHECK(r.status.up && r.chip.word(15) >> 8 == 50);
}

static void stop_means_stop() {
    Rig r;
    r.begin();
    ox::Sending::microphone(r.keyer);
    CHECK(r.until([&] { return r.chip.sending(); }, 500ms));
    r.link.stop();
    CHECK_EQ(r.chip.word(12), 0u);
    const size_t before = r.chip.told();
    r.set();
    ox::Sending::microphone(r.keyer);
    r.rest(1200ms);
    CHECK_EQ(r.chip.told(), before);
    r.keyer.let_go();
    r.status = {};
    r.link.start();
    CHECK(r.until([&] { return r.status.up && r.status.table; }));
    r.rest(200ms);
    CHECK_EQ(r.chip.word(12), 0u);
}

// ---- Morse

static std::vector<std::pair<Clock::time_point, bool>> edges(const FakeChip& chip) {
    std::vector<std::pair<Clock::time_point, bool>> all;
    for (const auto& e : chip.events())
        if (e.kind == 'G' && e.address == 203 &&
            (all.empty() ? !e.data[0] : all.back().second == bool(e.data[0])))
            all.emplace_back(e.time, !e.data[0]);
    return all;
}

static void morse_timing() {
    Rig r;
    r.begin();
    std::vector<size_t> steps, all;
    const auto text = morse_steps("ET E ET E ET E", 20, 3);  // a dot is 60 ms
    for (size_t n = 1; n <= text.size() + 1; ++n) all.push_back(n);
    ox::Sending::morse(r.keyer, text, [&](size_t n) { steps.push_back(n); });
    const auto end = Clock::now() + 5s;
    while (steps.size() < all.size() && Clock::now() < end) {
        ox::Sending::hold(r.keyer);
        r.rest(20ms);
    }
    CHECK(steps == all);
    const auto e = edges(r.chip);
    if (!CHECK_EQ(e.size(), 18u)) return;
    // "ET E " is down at 0, up at 1 dot, down at 4, up at 7, down at 14, up at 15, and 22 dots long.
    const std::vector<int> dots{0, 1, 4, 7, 14, 15};
    std::vector<double> late;
    for (size_t i = 0; i < e.size(); ++i) {
        const auto want = 60ms * (dots[i % 6] + 22 * static_cast<int>(i / 6));
        late.push_back(std::chrono::duration<double, std::milli>(e[i].first - e[0].first - want).count());
        CHECK_EQ(e[i].second, i % 2 == 0);
    }
    // A busy computer can see a few of them late, but lateness never adds up.
    auto sorted = late;
    std::sort(sorted.begin(), sorted.end());
    const auto off = std::count_if(late.begin(), late.end(),
                                   [&](double ms) { return std::abs(ms - sorted[sorted.size() / 2]) > 10; });
    CHECK(off <= 6);
    CHECK(!r.chip.key_down());
    CHECK_EQ(r.chip.word(12) & transmit_bits, 0u);  // Morse has no bit, only the key
}

static void morse_stops_at_once() {
    Rig r;
    r.begin();
    ox::Sending::morse(r.keyer, morse_steps("TTTTTTTT", 5, 3), [](size_t) {});  // dashes of 720 ms
    CHECK(r.until([&] { return r.chip.key_down(); }, 500ms));
    r.keyer.let_go();
    CHECK(!r.chip.key_down());
    r.rest(1000ms);
    CHECK_EQ(edges(r.chip).size(), 2u);

    // And when the service hangs.
    ox::Sending::morse(r.keyer, morse_steps("TTTTTTTT", 5, 3), [](size_t) {});
    CHECK(r.until([&] { return r.chip.key_down(); }, 500ms));
    std::this_thread::sleep_for(1300ms);
    CHECK(!r.chip.key_down());
    const size_t before = edges(r.chip).size();
    std::this_thread::sleep_for(1000ms);
    CHECK_EQ(edges(r.chip).size(), before);
}

// The chip doesn't take anything any more, so nobody knows what it would send with.
static void morse_ends_with_a_deaf_chip() {
    Rig r;
    r.begin();
    ox::Sending::morse(r.keyer, morse_steps("TTTTTTTT", 5, 3), [](size_t) {});
    CHECK(r.until([&] { return r.chip.key_down(); }, 500ms));
    r.chip.answers = false;
    const auto go_on = [&](Millis time) {
        for (const auto end = Clock::now() + time; Clock::now() < end; r.rest(50ms))
            ox::Sending::hold(r.keyer);
    };
    go_on(3500ms);
    CHECK(!r.chip.key_down() && r.keyer.failed());
    const size_t before = edges(r.chip).size();
    go_on(1000ms);
    CHECK_EQ(edges(r.chip).size(), before);
}

// The Morse thread hangs with the key down, and whoever lets go hangs with it. The link still works.
static void the_morse_thread_hangs() {
    Rig r;
    r.begin();
    const auto before = threads();
    ox::Sending::morse(r.keyer, morse_steps("TTTTTTTT", 5, 3), [](size_t) {});
    CHECK(r.until([&] { return r.chip.key_down(); }, 500ms));
    const auto more = since(before);
    if (!CHECK_EQ(more.size(), 1u)) return;
    stop_thread(more[0]);
    std::thread later([&] {
        std::this_thread::sleep_for(900ms);  // the guard is faster than the link
        CHECK(!r.chip.key_down());
        stand_still = false;
    });
    r.keyer.let_go();  // stands still too
    later.join();
    r.rest(200ms);
    CHECK(!r.chip.key_down());
}

int main(int argc, char** argv) {
    // One run would take long, so there are four at the same time.
    const std::string part = argc > 1 ? argv[1] : "";
    if (part == "press") {
        settings_go_before_a_press(0);
        settings_go_before_a_press(4);
        linux_sound_and_tuner();
        nobody_holds();
        letting_go_on_a_bad_line();
        letting_go_is_said_twice();
        a_press_that_fails();
        morse_timing();
        morse_stops_at_once();
        morse_ends_with_a_deaf_chip();
        the_morse_thread_hangs();
    } else if (part == "table") {
        the_table();
        never_while_sending();
        not_even_just_then();
        nor_when_nobody_can_tell();
        a_press_waits_for_the_table();
    } else if (part == "spoiled") {
        a_wrong_reading();
        a_block_we_dont_know();
        the_chip_doesnt_keep_it();
        a_write_that_spoils();
        a_restart_after_a_write_that_spoils();
        the_start_copy_is_read_twice();
        it_forgot_everything();
        it_forgot_and_said_nothing();
        it_forgets_while_we_wait();
    } else {
        the_start();
        after_a_crash();
        every_second();
        only_what_changed();
        power_and_frequency();
        dial_and_xit_together();
        a_bad_line();
        it_never_answers();
        it_is_deaf();
        the_updater_has_it();
        cutting_the_power();
        stop_means_stop();
    }
    return checks_failed();
}
