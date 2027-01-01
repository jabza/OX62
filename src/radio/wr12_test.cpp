// The link to the WR12 alone, with a pretend one that has every bad habit we know of. What the whole radio
// does with it is in wr12_service_test.
#include "wr12.hpp"

#include <sys/wait.h>
#include <systemd/sd-event.h>

#include <cstdlib>
#include <memory>

#include "check.hpp"
#include "common/paths.hpp"
#include "pretend_wr12.hpp"

using namespace ox;
using namespace ox::radio;
using namespace std::chrono_literals;

namespace {
const std::map<std::string, bool> yes{{"WR12-1 STM32 Virtual ComPort", true}};
constexpr int64_t two_metres = 145'500'000;

struct Bench {
    const std::string root = std::getenv("OX62_ROOT");
    const Wr12::Places places = Wr12::places();
    Loop loop;
    PretendWr12 box{root};
    std::atomic<bool> shut = true;  // the radio chip can't send
    int told = 0;
    std::unique_ptr<Wr12> wr12;

    Bench() {
        std::filesystem::create_directories(paths::run(""));
        std::filesystem::remove(places.mark);
        box.leaves = [this] {
            CHECK(shut);
            CHECK(marked());
        };
    }
    ~Bench() { wr12.reset(); }
    void start(const std::map<std::string, bool>& answers = yes, bool was_out = false) {
        wr12 = std::make_unique<Wr12>(loop, places, [this] { return shut.load(); }, [this] { ++told; });
        wr12->begin(answers, was_out);
    }
    bool marked() const { return std::filesystem::exists(places.mark); }
    const Wr12::Status& now() const { return wr12->status(); }

    // The promise, looked at after everything that happens.
    void judge() {
        if (!wr12 || !now().safe) return;
        CHECK(!marked());
        CHECK(!box.out());
        const auto relay = box.relay();
        if (!relay.empty() && box.plugged_in()) CHECK(Wr12::Clock::now() - relay.back().time >= 50ms);
    }
    void turn() {
        sd_event_run(loop.raw(), 2000);
        judge();
    }
    bool until(const std::function<bool()>& fn, Millis limit = 4000ms) {
        const auto end = Wr12::Clock::now() + limit;
        while (!fn()) {
            if (Wr12::Clock::now() > end) return false;
            turn();
        }
        return true;
    }
    void rest(Millis time) {
        until([] { return false; }, time);
    }
    // A WR12 that hears 2 m.
    void receiving() {
        box.plug_in();
        start();
        CHECK(until([this] { return now().safe; }));
        wr12->receive(two_metres);
        CHECK(until([this] { return now().receiving; }));
        CHECK(!now().safe && box.out());
    }
};

// ---- When all is well

void set_up_and_heard() {
    Bench b;
    b.start();
    CHECK(b.now().safe && !b.now().there);
    b.box.plug_in();
    CHECK(b.until([&] { return b.now().there; }));
    CHECK(!b.now().safe);
    CHECK(b.until([&] { return b.now().ready; }));
    CHECK(b.now().safe && !b.now().out);
    const char* const wanted[] = {"AT+BYPASS=1",    "AT+INIT",        "AT+LNAGAIN=15",    "AT+VGAGAIN=0",
                                  "AT+MIXERGAIN=0", "AT+LNAAGCENA=1", "AT+MIXERAGCENA=1", "AT+BYPASS=1"};
    const auto first = b.box.events();
    for (size_t i = 0; i < std::size(wanted) && i < first.size(); ++i)
        CHECK_EQ(first[i].command, std::string(wanted[i]));
    b.rest(2500ms);
    CHECK(b.box.count("AT+AYT") >= 2);
    CHECK(!b.box.count("AT+BYPASS=0") && !b.box.count("AT+FREQ"));

    b.wr12->receive(two_metres);
    CHECK(b.until([&] { return b.now().receiving; }, 1000ms));
    CHECK_EQ(b.box.hz(), two_metres);
    CHECK(b.box.out() && b.marked() && b.now().out && !b.now().safe);
    // The knob: the last place counts, and not every one in between.
    const size_t before = b.box.count();
    for (int i = 1; i <= 100; ++i) {
        b.wr12->receive(two_metres + i * 12'500);
        b.turn();
    }
    CHECK(b.until([&] { return b.now().hz == two_metres + 1'250'000; }, 1000ms));
    CHECK(b.box.count("AT+FREQ", before) < 90);
    CHECK_EQ(b.box.count("AT+BYPASS", before), 0u);

    b.wr12->receive({});
    CHECK(b.until([&] { return b.now().safe; }, 1000ms));
    // Never so soon after it said something that it would be deaf.
    CHECK_EQ(b.box.count("(deaf)"), 0u);
    CHECK(b.told > 3);
}

// It is asked back as soon as the chip could send, for whatever reason, and stays until it can't.
void only_while_the_chip_is_shut() {
    Bench b;
    b.shut = false;
    b.box.plug_in();
    b.start();
    // Nor is it set up, as nobody knows what its relay does then. Here it does the worst.
    b.box.has({"AT+INIT", 0, "OK", 0, true, false, false, true});
    CHECK(b.until([&] { return b.now().out; }));
    b.rest(1200ms);
    CHECK(!b.now().safe && !b.now().ready && !b.marked());
    CHECK_EQ(b.box.count("AT+BYPASS=1"), b.box.count());
    b.shut = true;
    b.wr12->judge();
    CHECK(b.until([&] { return b.box.out(); }));
    // In the middle of that somebody wants to send: back at once, and later all of it again.
    b.shut = false;
    b.wr12->judge();
    CHECK(b.until([&] { return !b.box.out(); }, 300ms));
    b.rest(500ms);
    CHECK(!b.now().safe);
    b.shut = true;
    b.wr12->judge();
    CHECK(b.until([&] { return b.now().safe && b.now().ready; }));

    b.shut = false;
    b.wr12->judge();
    b.wr12->receive(two_metres);
    b.rest(1500ms);
    CHECK_EQ(b.box.count("AT+BYPASS=0"), 0u);
    CHECK_EQ(b.box.hz(), two_metres);  // so that it's quick once it may
    b.shut = true;
    b.wr12->judge();
    CHECK(b.until([&] { return b.now().receiving; }, 500ms));
    b.shut = false;
    b.wr12->judge();
    CHECK(b.until([&] { return !b.box.out(); }, 200ms));
    CHECK(b.until([&] { return b.now().safe; }, 500ms));
    b.rest(300ms);
    CHECK_EQ(b.box.count("AT+BYPASS=0"), 1u);
}

// ---- Which one it is

void asked_about() {
    Bench b;
    PretendWr12::other_device(b.root, "ttyACM3", "1546", "01a8", "a GPS");
    b.start({});
    b.rest(600ms);
    CHECK(!b.now().there && b.now().safe);
    b.box.plug_in("ttyACM1", "42");
    CHECK(b.until([&] { return b.now().asks; }));
    CHECK(!b.now().safe && !b.now().one);
    CHECK_EQ(b.wr12->id(), "42 STM32 Virtual ComPort");
    b.rest(1200ms);
    CHECK_EQ(b.box.count(), 0u);  // not a word to it before anybody said what it is
    b.wr12->answers({{b.wr12->id(), false}});
    CHECK(b.now().safe && !b.now().asks);
    CHECK_EQ(b.now().others.size(), 1u);
    b.rest(1200ms);
    CHECK_EQ(b.box.count(), 0u);
    b.wr12->answers({{b.wr12->id(), true}});
    CHECK(!b.now().safe);
    CHECK(b.until([&] { return b.now().safe && b.now().ready; }));
    CHECK_EQ(b.now().port, "ttyACM1");
    b.wr12->answers({{b.wr12->id(), false}});
    const size_t before = b.box.count();
    b.rest(1500ms);
    CHECK_EQ(b.box.count(), before);
    b.box.pull_out();
    PretendWr12::other_device(b.root, "ttyACM3", "", "", "");
}

// Before the settings are known, whatever is plugged in counts as a WR12 that is out of its bypass.
void before_anything_is_known() {
    Bench b;
    b.box.plug_in();
    Wr12 early(b.loop, b.places, [] { return true; }, [] {});
    CHECK(early.status().there && !early.status().safe);
    early.receive(two_metres);
    b.rest(700ms);
    CHECK(!early.status().safe && !b.box.count());
    early.begin(yes, false);
    CHECK(b.until([&] { return early.status().receiving; }));
}

// ---- Bad habits

void how_it_answers() {
    for (const int kind : {0, 1, 2}) {
        Bench b;
        b.box.echoes = kind != 1;
        b.box.only_cr = kind != 0;
        b.receiving();
        b.wr12->receive({});
        CHECK(b.until([&] { return b.now().safe; }, 1000ms));
    }
}

void it_says_error() {
    Bench b;
    b.receiving();
    // It can't go there: said once, and it goes on hearing where it was.
    b.box.has({"AT+FREQ=999", 0, "ERROR", 0, false});
    size_t before = b.box.count();
    b.wr12->receive(999'000'000);
    CHECK(b.until([&] { return b.now().refused; }, 1000ms));
    b.rest(1500ms);
    CHECK_EQ(b.box.count("AT+FREQ", before), 1u);
    CHECK_EQ(b.now().hz, two_metres);
    b.wr12->receive(two_metres + 25'000);
    CHECK(!b.now().refused);
    CHECK(b.until([&] { return b.now().hz == two_metres + 25'000; }, 1000ms));

    // To the way back: still out, and asked again until it says OK.
    b.box.has({"AT+BYPASS=1", 2, "ERROR", 0, false});
    b.wr12->receive({});
    b.rest(800ms);
    CHECK(!b.now().safe && b.box.out());
    CHECK(b.until([&] { return b.now().safe; }));
    // Or it did, and says that it didn't.
    b.wr12->receive(two_metres);
    CHECK(b.until([&] { return b.now().receiving; }, 1000ms));
    b.box.has({"AT+BYPASS=1", 1, "ERROR", 0, true});
    b.wr12->receive({});
    b.rest(300ms);
    CHECK(!b.now().safe && !b.box.out());
    CHECK(b.until([&] { return b.now().safe; }));

    // To the way out: nobody knows whether it went.
    for (const bool went : {false, true}) {
        before = b.box.count();
        b.box.has({"AT+BYPASS=0", 1, "ERROR", 0, went});
        b.wr12->receive(two_metres);
        CHECK(b.until([&] { return b.box.count("AT+BYPASS=0", before) == 1; }, 1000ms));
        b.rest(50ms);
        CHECK(!b.now().safe && !b.now().receiving);
        b.wr12->receive({});
        CHECK(b.until([&] { return b.now().safe; }, 500ms));
    }
    // Just after its power came back the first answer to this can be ERROR.
    b.box.has({"AT+AYT", 1, "ERROR"});
    before = b.box.count();
    b.rest(2500ms);
    CHECK(b.now().ready && b.now().safe);
    CHECK_EQ(b.box.count("AT+INIT", before), 0u);
    // But not every time: then it is set up again.
    b.box.has({"AT+AYT", 3, "ERROR"});
    CHECK(b.until([&] { return !b.now().ready; }, 5000ms));
    CHECK(b.now().safe);  // it was in its bypass, and nothing was said since
    CHECK(b.until([&] { return b.now().ready; }, 6000ms));
}

void not_set_up() {
    Bench b;
    b.box.has({"AT+LNAGAIN", 0, "ERROR"});
    b.box.plug_in();
    b.start();
    CHECK(b.until([&] { return b.now().silent; }, 8000ms));
    CHECK(!b.now().safe);
    b.box.behaves();
    CHECK(b.until([&] { return b.now().ready && b.now().safe; }, 20'000ms));
    CHECK(!b.now().silent);

    // Pulled out in the middle of it, its relay could be anywhere.
    b.box.pull_out();
    CHECK(b.until([&] { return !b.now().there; }));
    b.box.has({"AT+VGAGAIN", 1, "", 0, true, true});
    b.box.plug_in();
    CHECK(b.until([&] { return b.now().lost; }, 9000ms));
    CHECK(!b.now().safe);
}

// It hangs while it receives. Whether its relay moved, nobody knows.
void it_hangs() {
    Bench b;
    b.receiving();
    b.box.has({"AT+AYT", 1, "", 0, false, false, true});
    CHECK(b.until([&] { return !b.now().ready; }, 4000ms));
    CHECK(!b.now().safe && b.now().out && b.marked());
    CHECK(b.until([&] { return b.now().silent; }, 8000ms));
    b.wr12->receive({});
    b.rest(1000ms);
    CHECK(!b.now().safe);
    b.box.behaves();  // it wakes up
    CHECK(b.until([&] { return b.now().safe; }, 10'000ms));

    // In its bypass it does no harm.
    b.box.has({"AT+AYT", 1, "", 0, false, false, true});
    CHECK(b.until([&] { return b.now().silent; }, 10'000ms));
    CHECK(b.now().safe);
}

// It answers late, and later than we wait. The answer to the way out must never pass for one to the way back.
void it_answers_late() {
    for (const int ms : {30, 300, 700, 1300}) {
        Bench b;
        b.receiving();
        b.wr12->receive({});
        CHECK(b.until([&] { return b.now().safe; }));
        b.box.has({"AT+BYPASS=0", 0, "OK", ms});
        b.wr12->receive(two_metres);
        CHECK(b.until([&] { return b.box.out(); }, 1000ms));
        // It leaves while its answer is still coming, and then doesn't do what it is told next.
        b.box.has({"AT+BYPASS=1", 1, "", -1, false});
        b.wr12->receive({});
        CHECK(b.until([&] { return b.now().safe; }, 10'000ms));
        b.rest(3500ms);
        CHECK(b.now().safe && b.now().ready);
        // And everything late.
        b.box.behaves();
        b.box.has({"AT+", 0, "OK", ms});
        b.wr12->receive(two_metres);
        // Slower than we wait, it may not get there at all.
        const bool gets_there = b.until([&] { return b.now().receiving; }, 6000ms);
        CHECK(gets_there || ms > 500);
        b.wr12->receive({});
        b.rest(3000ms);
        b.box.behaves();
        CHECK(b.until([&] { return b.now().safe; }, 20'000ms));
    }
}

// Answers that never come, now and then.
void it_loses_some() {
    Bench b;
    b.receiving();
    for (int i = 0; i < 8; ++i) {
        b.box.has({i % 2 ? "AT+BYPASS" : "AT+FREQ", 1 + i % 3 / 2, "", -1, i % 4 < 2});
        b.wr12->receive(two_metres + i * 100'000);
        CHECK(b.until([&] { return b.now().receiving && b.now().hz == two_metres + i * 100'000; }, 8000ms));
        b.wr12->receive({});
        CHECK(b.until([&] { return b.now().safe; }, 8000ms));
    }
}

void it_never_stops_talking() {
    Bench b;
    b.receiving();
    b.box.endless = true;  // and there is "OK" in every line of it
    b.wr12->receive({});
    b.rest(2000ms);
    CHECK(!b.now().ready);
    b.box.out() ? CHECK(!b.now().safe) : true;
    b.box.endless = false;
    CHECK(b.until([&] { return b.now().safe; }, 10'000ms));
}

// ---- Pulled out

void pulled_out() {
    Bench b;
    b.receiving();
    b.wr12->receive({});
    CHECK(b.until([&] { return b.now().safe; }));
    b.box.pull_out();
    b.rest(1000ms);
    CHECK(b.now().safe && !b.now().lost && !b.now().there);  // it was in its bypass
    b.box.plug_in("ttyACM1");
    CHECK(b.until([&] { return b.now().there; }));
    CHECK(!b.now().safe);
    CHECK(b.until([&] { return b.now().ready; }));

    // While it receives, and in the middle of every command that matters.
    for (const char* command : {"AT+AYT", "AT+FREQ", "AT+BYPASS=0", "AT+BYPASS=1"}) {
        const bool out_first = std::string(command) != "AT+BYPASS=0";
        if (out_first) {
            b.wr12->receive(two_metres);
            CHECK(b.until([&] { return b.now().receiving; }, 6000ms));
        }
        b.box.has({command, 1, "", 0, std::string(command) == "AT+BYPASS=0", true});
        if (std::string(command) == "AT+BYPASS=1")
            b.wr12->receive({});
        else
            b.wr12->receive(two_metres + 100'000);
        CHECK(b.until([&] { return !b.box.plugged_in(); }, 3000ms));
        CHECK(!b.now().safe);
        CHECK(b.until([&] { return b.now().lost; }, 5000ms));
        CHECK(!b.now().safe && b.marked() && b.wr12->may_be_out());
        b.wr12->receive({});
        b.box.plug_in("ttyACM0");
        CHECK(b.until([&] { return b.now().safe; }, 9000ms));
        CHECK(!b.now().lost);
    }

    // A person took it out of the antenna line. As long as it's plugged in, only its own word counts.
    b.wr12->receive(two_metres);
    CHECK(b.until([&] { return b.now().receiving; }));
    b.wr12->gone_for_good();
    CHECK(!b.now().safe && b.box.out());
    b.box.pull_out();
    CHECK(b.until([&] { return b.now().lost; }, 5000ms));
    b.box.out_of_the_line();
    b.wr12->gone_for_good();
    CHECK(!b.marked() && !b.wr12->may_be_out());
    b.rest(600ms);
    CHECK(!b.now().lost && b.now().safe);
}

// Its USB stumbles, and it comes back by the same name or another, with its relay as it was.
void it_stumbles() {
    Bench b;
    b.receiving();
    int n = 0;
    for (const int ms : {0, 100, 900}) {
        b.box.hiccup(n++ % 2 ? "ttyACM0" : "ttyACM1", Millis(ms));
        CHECK(b.box.out() && !b.now().safe);
        CHECK(b.until([&] { return b.now().receiving; }, 9000ms));
        CHECK(!b.now().lost);
    }
    b.box.hiccup("ttyACM5", 100ms);
    b.wr12->receive({});
    CHECK(b.until([&] { return b.now().safe; }, 9000ms));
}

// ---- Stopped and killed

void ended() {
    Bench b;
    b.receiving();
    b.wr12.reset();
    CHECK(!b.box.out() && !b.marked());
    // With a command on its way, and one that answers late.
    for (const char* command : {"AT+AYT", "AT+BYPASS=0", "AT+FREQ"}) {
        b.start();
        b.wr12->receive(two_metres);
        if (std::string(command) != "AT+BYPASS=0") CHECK(b.until([&] { return b.now().receiving; }, 6000ms));
        b.box.has({command, 1, "OK", 60});
        const size_t before = b.box.count(command);
        b.wr12->receive(two_metres + 100'000);
        CHECK(b.until([&] { return b.box.count(command) > before; }, 6000ms));
        b.wr12.reset();
        CHECK(!b.box.out());
        CHECK(!b.marked());
    }
    // It doesn't answer: whoever comes next has to know.
    b.start();
    b.wr12->receive(two_metres);
    CHECK(b.until([&] { return b.now().receiving; }, 6000ms));
    b.box.has({"AT+", 0, "", -1, false});
    b.wr12.reset();
    CHECK(b.box.out() && b.marked());
    b.box.behaves();
    Wr12::put_back(b.places);
    CHECK(!b.box.out() && b.marked());
    b.start();
    CHECK(!b.now().safe);
    CHECK(b.until([&] { return b.now().safe && !b.marked(); }, 9000ms));
}

// The last command of the one that was killed is answered long after the next one began.
void after_a_crash() {
    for (const int ms : {50, 900, 2000}) {
        Bench b;
        b.box.plug_in();
        b.box.has({"AT+BYPASS=0", 0, "OK", ms});
        const pid_t child = ::fork();
        if (!child) {
            Loop loop;
            Wr12 wr12(loop, b.places, [] { return true; }, [] {});
            wr12.begin(yes, false);
            wr12.receive(two_metres);
            loop.after(8000ms, [] { ::_exit(1); });
            for (;;) {
                sd_event_run(loop.raw(), 1000);
                if (std::filesystem::exists(b.places.mark)) ::_exit(0);  // it was just told to leave
            }
        }
        int status = 1;
        CHECK(::waitpid(child, &status, 0) == child && status == 0);
        CHECK(b.marked());
        // The first two are lost, so that only a wrong answer could pass for a right one.
        b.box.has({"AT+BYPASS=1", 2, "", -1, false});
        b.start();
        CHECK(!b.now().safe);
        CHECK(b.until([&] { return b.now().safe; }, 15'000ms));
        CHECK(!b.box.out());
    }
    // It wasn't there when the radio was switched on again.
    Bench b;
    b.start(yes, true);
    CHECK(!b.now().safe);
    CHECK(b.until([&] { return b.now().lost; }, 5000ms));
}
}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::vector<void (*)()>> parts{
        {set_up_and_heard, only_while_the_chip_is_shut, asked_about, before_anything_is_known,
         how_it_answers},
        {it_says_error, not_set_up, it_hangs, it_loses_some, it_never_stops_talking},
        {it_answers_late, after_a_crash},
        {pulled_out, it_stumbles, ended},
    };
    for (const auto test : parts.at(argc > 1 ? std::stoul(argv[1]) : 0)) test();
    return checks_failed();
}
