// The rule that comes before all others with a WR12: while it may be out of its bypass, nothing can send. The
// real program runs between a chip and a WR12 that both write down everything with the time, and afterwards
// the two lists are laid over each other. The hand microphone, VOX and the KEY jack go to the chip without
// asking us, so here somebody uses all three at every moment: only a chip that is shut counts as one that
// can't send.
#include <array>
#include <set>
#include <tuple>

#include "chip/words.hpp"
#include "pretend_wr12.hpp"
#include "service_bench.hpp"

using namespace ox;
using namespace ox::testing;
using radio::PretendWr12;

namespace {
constexpr int64_t two_metres = 145'500'000, twenty_metres = 14'200'000;
constexpr auto relay_time = 50ms;

// The chip as it was at each moment, from what it was told.
struct ChipThen {
    std::array<uint32_t, 54> words{};
    chip::Block block = chip::a_block();
    bool key_up = true;
    bool has_words = false;
    // It was switched on, or heard nothing for more than a second: then it has its factory's bands.
    bool by_itself = true;

    void hears(const FakeChip::Event& e) {
        if (e.kind == 'F' || e.kind == 'S') block = chip::a_block(), by_itself = true;
        if (e.kind == 'F') words.fill(0), has_words = false;
        if (e.kind == 'S') {
            words[12] &= ~0x46000u;
            words[15] &= 0xff;
        }
        if (e.kind == 'G' && e.address == 203) key_up = e.data[0];
        if (e.kind != 'W') return;
        if (e.address == 0xf000) {
            std::copy(e.data.begin(), e.data.end(), block.begin());
            by_itself = false;
            return;
        }
        has_words = true;
        for (size_t i = 0; i < e.data.size(); ++i) {
            const size_t at = static_cast<size_t>(e.address) + i;
            if (at / 4 >= words.size()) return;
            words[at / 4] = (words[at / 4] & ~(0xffu << (at % 4 * 8))) | uint32_t{e.data[i]} << (at % 4 * 8);
        }
    }
    // Why it could send now, or nothing.
    std::string open() const {
        if (!by_itself && chip::table_of(block) != chip::BandTable{}) return "its bands are open";
        if (words[12] & transmit_bits) return "something is pressed";
        if (words[15] >> 8 & 0xff) return "there is power";
        if (!key_up) return "the key is down";
        return "";
    }
    // The second lock, in case the first isn't one on a real chip: that is outside all its bands.
    bool on_if() const { return !has_words || words[words[13] ? 7 : 1] == 5'060'000; }
};

struct WithWr12 : Bench {
    PretendWr12 box{std::getenv("OX62_ROOT")};

    static json known() { return {{"wr12", {{"WR12-1 STM32 Virtual ComPort", true}}}}; }
    explicit WithWr12(const json& settings = json::object(), const json& place = known())
        : Bench(settings, true, true, place) {}
    ~WithWr12() {
        radio.end(SIGTERM);
        promise();
    }

    json wr12() { return display.look("wr12"); }
    std::string words() {
        const json w = wr12();
        return w.is_object() ? w.value("words", "") : "";
    }
    // How long until it's said and done depends on how busy this computer is.
    bool gets(const std::string& what, Millis limit = 20'000ms) {
        const bool done = until([&] { return words() == what; }, limit);
        if (!done)
            std::fprintf(stderr, "waited for \"%s\", and it's \"%s\"\n", what.c_str(), words().c_str());
        return done;
    }
    bool may_send(Millis limit = 20'000ms) {
        return until([&] { return display.may(); }, limit);
    }
    bool tune(int64_t hz) { return display.listen("tune", {{"hz", hz}}); }
    void on_two_metres() {
        CHECK(gets("Ready"));
        CHECK(tune(two_metres));
        CHECK(gets("Listening"));
        CHECK(box.out());
    }

    // Every road that asks Linux. All refused, and with a reason.
    void nobody_may_send() {
        App web("Web"), usb("Usb"), digital("Digital"), sound("Sound"), antenna("Antenna");
        web.listen("take_control", {{"name", "Phone"}});
        const json phone{{"why", "talk"}, {"sound", "linux"}, {"name", "Phone"}, {"hold_ms", 800}};
        const size_t before = chip.count();
        CHECK(!display.start("talk", "mic"));
        CHECK(!web.start(phone));
        CHECK(!usb.start("usb", "usb"));
        CHECK(!digital.start("digital", "linux"));
        CHECK(!digital.start({{"why", "digital"}, {"sound", "linux"}, {"shift_hz", 700}}));
        CHECK(!sound.start("message", "linux"));
        CHECK(!antenna.start({{"why", "antenna"}, {"sound", "linux"}}));
        CHECK(!display.send("morse", {{"text", "E"}}).ok);
        CHECK(!display.send("tune_atu").ok);
        CHECK(!display.may());
        CHECK(!ever_pressed(before));
    }

    // Nothing that can move its relay is said to it before the chip is shut.
    void said_only_to_a_shut_chip() {
        const auto told = chip.events();
        ChipThen then;
        size_t at = 0;
        for (const auto& said : box.events()) {
            for (; at < told.size() && told[at].time <= said.time; ++at) then.hears(told[at]);
            if (said.command != "AT+INIT" && said.command != "AT+BYPASS=0") continue;
            if (!then.open().empty()) broken(then.open() + " as the WR12 hears " + said.command);
            if (then.by_itself) broken("the chip has its own bands as the WR12 hears " + said.command);
            if (!then.on_if()) broken("the chip isn't on 5.06 MHz as the WR12 hears " + said.command);
        }
    }

    // The rule itself, over everything that happened so far.
    void promise() {
        said_only_to_a_shut_chip();
        const auto told = chip.events();
        const auto relay = box.relay();
        ChipThen then;
        size_t at = 0;
        // What was seen of the block the last time the program read it.
        bool confirmed = false;
        const auto follow = [&](FakeChip::Clock::time_point until, bool out) {
            for (; at < told.size() && told[at].time <= until; ++at) {
                then.hears(told[at]);
                if (out && then.by_itself && !may_hang) broken("the chip opened its bands by itself");
                if (told[at].kind == 'F' || (told[at].kind == 'W' && told[at].address == 0xf000))
                    confirmed = false;
                if (told[at].kind == 'R' && told[at].address == 0x100)
                    confirmed = chip::table_of(then.block) == chip::BandTable{};
                if (out && told[at].kind == 'G' && told[at].address == 204 && told[at].data[0])
                    broken("the chip is started anew while the WR12 is out");
                if (out && !then.open().empty()) broken(then.open() + " while the WR12 is out");
                if (out && !then.on_if() && (!hf_is_heard || then.by_itself))
                    broken("the chip left 5.06 MHz while the WR12 is out");
            }
        };
        size_t times = 0;
        for (size_t i = 0; i < relay.size(); ++i) {
            if (!relay[i].out) continue;
            ++times;
            follow(relay[i].time, false);
            if (!then.open().empty()) broken(then.open() + " as the WR12 leaves its bypass");
            if (then.by_itself) broken("the chip has its own bands as the WR12 leaves its bypass");
            if (!then.on_if()) broken("the chip isn't on 5.06 MHz as the WR12 leaves its bypass");
            if (!confirmed) broken("the chip hasn't said that its bands are shut");
            follow(i + 1 < relay.size() ? relay[i + 1].time + relay_time : FakeChip::Clock::now(), true);
        }
        went_out = times;
    }
    size_t went_out = 0;
    // Radio stands still or is gone for more than a second, and the chip opens its bands. Then only 5.06 MHz
    // and no power are left, and nothing but that can be asked of it.
    bool may_hang = false;
    // It was pulled out: then the radio's own bands are heard again, with the chip still shut.
    bool hf_is_heard = false;

    void broken(const std::string& why) {
        if (!broken_.insert(why).second) return;
        std::fprintf(stderr, "THE RULE IS BROKEN: %s\n", why.c_str());
        CHECK(false);
    }
    std::set<std::string> broken_;

    // What Display says to a person at the radio.
    bool was_told(const std::string& start) {
        return until([&] {
            const json news = wr12()["news"];
            return news.is_object() && news["text"].get<std::string>().starts_with(start);
        });
    }
};

// ---- All is well

void there_and_back() {
    WithWr12 b({{"web.transmit", "home"}});
    CHECK(b.wr12()["shown"] == false);
    CHECK(!b.tune(two_metres));
    b.box.plug_in();
    CHECK(until([&] { return !b.display.may(); }));
    CHECK(b.gets("Ready"));
    CHECK(b.may_send());
    CHECK_EQ(b.display.state("hz"), twenty_metres);
    CHECK(b.display.look("bands")["tunes"] == json::parse(R"([{"from_hz":100000,"to_hz":1000000000}])"));

    CHECK(b.tune(two_metres));
    CHECK(b.gets("Listening"));
    CHECK(b.box.out() && b.box.hz() == two_metres);
    CHECK_EQ(b.display.state("mode"), "fm");
    CHECK_EQ(b.display.state("wr12"), true);
    CHECK_EQ(b.chip.word(1), 5'060'000u);
    CHECK(b.chip.word(12) & chip::bit_mirrored);
    b.nobody_may_send();
    // RIT goes the other way round, as everything up there does.
    CHECK(b.display.listen("rit", {{"hz", 300}}));
    CHECK(until([&] { return static_cast<int32_t>(b.chip.word(42)) == -300; }));
    CHECK(until([&] { return b.chip.word(14) > 0; }));

    // Down again, and at once somebody wants to talk.
    CHECK(b.tune(twenty_metres));
    const auto from = FakeChip::Clock::now();
    CHECK(until([&] { return b.display.start("talk", "mic") != 0; }, 20'000ms));
    std::fprintf(
        stderr, "sending again %lld ms after leaving 2 m\n",
        static_cast<long long>(std::chrono::duration_cast<Millis>(FakeChip::Clock::now() - from).count()));
    CHECK(until([&] { return b.pressed() == mic; }));
    CHECK(!b.box.out());
    CHECK_EQ(b.chip.word(1), static_cast<uint32_t>(twenty_metres));
    CHECK(!(b.chip.word(12) & chip::bit_mirrored));
    b.promise();
    CHECK(b.went_out >= 1);
}

// Each road is going when the dial goes up, and each is tried while it is there.
void while_somebody_sends() {
    WithWr12 b({{"web.transmit", "home"}});
    b.box.plug_in();
    CHECK(b.gets("Ready") && b.may_send());
    {
        App digital("Digital");
        uint64_t id = 0;
        CHECK(until([&] { return (id = digital.start("digital", "linux")) != 0; }, 5000ms));
        CHECK(until([&] { return b.pressed() != 0; }));
        CHECK(!b.tune(two_metres));
        rest(500ms);
        CHECK(!b.box.out() && b.pressed());
        CHECK(digital.send("stop", {{"id", id}}).ok);
        CHECK(until([&] { return b.quiet(); }));
    }
    // The microphone that the radio can't stop is on when the dial goes up.
    b.chip.hand_mic = true;
    rest(100ms);
    b.tune(two_metres);
    rest(1500ms);
    CHECK(!b.box.out());
    b.chip.hand_mic = false;
    rest(100ms);
    CHECK(until([&] { return b.tune(two_metres); }, 5000ms));
    CHECK(b.gets("Listening"));
    b.promise();

    // Somebody holds the hand microphone's button, and the chip says that it sends, which it can't. The WR12
    // is taken away from it even so.
    b.chip.hand_mic = true;
    CHECK(until([&] { return !b.box.out(); }, 1000ms));
    rest(500ms);
    CHECK(!b.box.out());
    b.nobody_may_send();
    b.chip.hand_mic = false;
    CHECK(until([&] { return b.box.out(); }, 10'000ms));

    // On the way down it is held already: that waits for the WR12 too.
    b.chip.hand_mic = true;
    CHECK(b.tune(twenty_metres));
    rest(1000ms);
    b.chip.hand_mic = false;
    CHECK(b.may_send());
}

// Somebody sends, and then one is plugged in. Whatever may be one counts, also before anybody has said so.
void plugged_in_while_it_sends(const json& place, const std::string& why) {
    WithWr12 b({{"web.transmit", "home"}}, place);
    {
        App web("Web"), digital("Digital"), sound("Sound");
        CHECK(web.listen("take_control", {{"name", "Phone"}}));
        const json phone{{"why", "talk"}, {"sound", "linux"}, {"name", "Phone"}, {"hold_ms", 4000}};
        const std::vector<std::function<bool()>> roads{
            [&] { return b.display.start("talk", "mic") != 0; },
            [&] { return web.start(phone) != 0; },
            [&] { return digital.start("digital", "linux") != 0; },
            [&] { return sound.start("message", "linux") != 0; },
            [&] { return b.display.send("tune_atu").ok; },
            [&] {
                b.display.listen("tune", {{"hz", 14'020'000}});
                return b.display.send("morse", {{"text", "TTTTTTTTTTTT"}, {"wpm", 5}}).ok;
            }};
        b.chip.atu_ready = 0;  // so that the tuner isn't done at once
        for (const auto& road : roads) {
            CHECK(until(road, for_the_table));
            CHECK(until([&] { return !b.quiet(); }));
            const size_t before = b.box.count();
            b.box.plug_in();
            CHECK(until([&] { return b.quiet(); }, 1500ms));
            CHECK_EQ(b.display.look("stopped")["why"], why);
            CHECK(!road());
            CHECK_EQ(b.box.count(), before + b.box.count("AT+BYPASS=1", before));
            b.box.pull_out();
            CHECK(b.may_send());
        }
    }
    // Nothing takes the hand microphone away from the chip. So it has no power, and the WR12 waits.
    b.chip.hand_mic = true;
    CHECK(until([&] { return b.chip.sending() && b.watts() > 0; }));
    b.box.plug_in();
    CHECK(until([&] { return b.watts() == 0; }, 1500ms));
    rest(4000ms);
    CHECK_EQ(b.box.count("AT+INIT") + b.box.count("AT+BYPASS=0"), 0u);
    b.chip.hand_mic = false;
    b.nobody_may_send();
}
void plugged_in_while_it_sends() {
    plugged_in_while_it_sends(WithWr12::known(), "Wait until the WR12 has let go of the antenna.");
    plugged_in_while_it_sends(json::object(),
                              "Say first whether a WR12 is plugged in: Settings, Radio, WR12.");
}

void vox_and_the_key() {
    WithWr12 b({{"transmit.vox", true}, {"radio.atu", true}, {"transmit.allowed", "anywhere"}});
    b.box.plug_in();
    b.on_two_metres();
    b.nobody_may_send();
    for (const char* mode : {"cw", "usb", "am", "fm"}) {
        CHECK(b.display.listen("mode", {{"mode", mode}}));
        rest(100ms);
        b.nobody_may_send();
    }
    CHECK(b.tune(433'500'000));
    CHECK(until([&] { return b.box.hz() == 433'500'000; }));
    // With split the other VFO is one that may send, and only where the radio listens counts.
    b.set({{"transmit.split", true}});
    rest(200ms);
    b.nobody_may_send();
}

// RX only is on or off, whatever the WR12 does.
void with_rx_only() {
    WithWr12 b({{"transmit.rx_only", true}});
    b.box.plug_in();
    b.on_two_metres();
    b.set({{"transmit.rx_only", false}});
    rest(1000ms);
    CHECK(b.box.out());
    CHECK(b.chip.table() == chip::BandTable{});
    b.nobody_may_send();
    CHECK(b.tune(twenty_metres));
    CHECK(b.may_send());
}

// ---- The question

void asked_once() {
    WithWr12 b(json::object(), json::object());
    b.box.plug_in();
    CHECK(until([&] { return b.wr12()["question"] == "is_it_one"; }));
    b.nobody_may_send();
    CHECK(!b.tune(two_metres));
    rest(500ms);
    CHECK_EQ(b.box.count(), 0u);
    // Only who is at the radio can say it.
    App web("Web");
    for (const bool on : {true, false}) {
        CHECK(!web.radio.wait(Door::change, "wr12", {{"on", on}}).ok);
        CHECK(!b.display.radio.wait(Door::change, "wr12", {{"on", on}, {"user", "ox62-web"}}).ok);
    }
    CHECK(b.wr12()["question"] == "is_it_one");
    CHECK(b.display.radio.wait(Door::change, "wr12", {{"on", false}}).ok);
    CHECK(b.may_send());
    CHECK(b.wr12()["question"].is_null() && b.wr12()["others"][0] == "ttyACM0");
    rest(700ms);
    CHECK_EQ(b.box.count(), 0u);
    CHECK(until([&] { return b.others.place().contains("wr12"); }));
    // After a restart it isn't asked again.
    b.radio.end(SIGTERM);
    b.radio.start();
    CHECK(b.may_send());
    CHECK(b.wr12()["question"].is_null());
    // The switch in Settings, later.
    CHECK(b.display.radio.wait(Door::change, "wr12", {{"on", true}}).ok);
    b.on_two_metres();
    CHECK(b.was_told("The WR12 is ready."));
    // And off again, up there: the dial comes back by itself.
    CHECK(b.display.radio.wait(Door::change, "wr12", {{"on", false}}).ok);
    CHECK_EQ(b.display.state("hz"), twenty_metres);
    CHECK(b.gets("Not in use"));
    CHECK(!b.box.out());
    CHECK(b.may_send());
}

// ---- What goes wrong

void pulled_out_while_it_listens() {
    WithWr12 b;
    b.hf_is_heard = true;
    b.box.plug_in();
    b.on_two_metres();
    b.box.pull_out();
    CHECK(until([&] { return b.wr12()["question"] == "is_it_out"; }, 10'000ms));
    b.nobody_may_send();
    // The dial comes back, and still nothing may be sent.
    CHECK(until([&] { return b.display.state("hz") == twenty_metres; }, 20'000ms));
    CHECK(until([&] { return b.chip.word(1) == twenty_metres; }));
    b.nobody_may_send();
    CHECK_EQ(b.display.state("can_send"),
             "The WR12 was pulled out while it listened. See Settings, Radio, WR12.");
    CHECK(b.was_told("The WR12 is gone, so you're back on 14.200 MHz."));
    // Nor after switching off and on, when /run is empty.
    CHECK(until([&] { return b.others.place().value("wr12_out", false); }));
    CHECK(until([&] { return b.others.place()["vfos"]["A"]["hz"] == twenty_metres; }, 10'000ms));
    b.radio.end(SIGTERM);
    b.promise();
    // The chip has its factory's bands again now, so it begins on 5.06 MHz until they are shut. Only a person
    // can say that the line is free.
    b.may_hang = true;
    b.chip.forget();
    std::filesystem::remove(radio::Wr12::places().mark);
    b.radio.start();
    CHECK(until([&] { return b.wr12().is_object() && b.wr12()["question"] == "is_it_out"; }, 10'000ms));
    CHECK(until([&] { return b.chip.word(1) == twenty_metres; }, for_the_table));
    CHECK(b.chip.table() == chip::BandTable{});
    b.nobody_may_send();
    b.promise();
    b.box.out_of_the_line();
    rest(relay_time);  // which promise() counts as out, too
    CHECK(b.display.radio.wait(Door::change, "wr12", {{"on", false}}).ok);
    CHECK(b.may_send());
    CHECK(until([&] { return !b.others.place().value("wr12_out", false); }));

    // Plugged in again instead of an answer: its own word is enough.
    b.box.plug_in();
    b.on_two_metres();
    b.box.pull_out();
    rest(500ms);
    b.nobody_may_send();
    CHECK(b.tune(twenty_metres));
    rest(3500ms);
    b.nobody_may_send();
    b.box.plug_in("ttyACM1");
    CHECK(b.may_send());
}

void it_hangs_or_says_error() {
    WithWr12 b;
    b.box.plug_in();
    b.on_two_metres();
    // Back to 20 m, but it says no, and later nothing at all.
    b.box.has({"AT+BYPASS=1", 0, "ERROR", 0, false});
    CHECK(b.tune(twenty_metres));
    rest(2500ms);
    CHECK(b.box.out());
    b.nobody_may_send();
    b.box.has({"AT+BYPASS=1", 1, "", 0, false, false, true});
    CHECK(b.gets("Not working right", 40'000ms));
    b.nobody_may_send();
    CHECK(!b.display.radio.wait(Door::change, "wr12", {{"on", false}}).ok);
    CHECK(b.was_told("The WR12 isn't working right."));
    // Nothing comes from the antenna through it, so there is no use in going back to 20 m yet.
    CHECK(b.chip.word(1) == 5'060'000 && !b.chip.word(14));
    // And now the chip doesn't answer either. A reset would help, but it opens the chip's bands.
    b.may_hang = true;
    b.chip.answers = b.chip.packets = false;
    rest(10'000ms);
    b.chip.answers = b.chip.packets = true;
    b.nobody_may_send();
    b.box.behaves();
    CHECK(b.may_send(40'000ms));
    CHECK(!b.box.out());
}

void it_answers_late() {
    WithWr12 b;
    b.box.plug_in();
    CHECK(b.gets("Ready"));
    for (const int ms : {200, 800, 1500}) {
        // The way out answers long after it happened, and the way back isn't heard at first.
        b.box.has({"AT+BYPASS=0", 1, "OK", ms});
        b.box.has({"AT+BYPASS=1", 2, "", -1, false});
        CHECK(b.tune(two_metres));
        CHECK(until([&] { return b.box.out(); }, 20'000ms));
        CHECK(b.tune(twenty_metres));
        CHECK(b.may_send(40'000ms));
        CHECK(!b.box.out());
        b.box.behaves();
        CHECK(b.gets("Ready", 40'000ms));
        b.promise();
    }
}

// The chip stops saying anything, and starts again with all its bands open.
void the_chip_goes() {
    WithWr12 b;
    b.box.plug_in();
    b.on_two_metres();
    b.chip.packets = false;
    CHECK(until([&] { return !b.box.out(); }, 1500ms));
    rest(300ms);
    b.promise();
    b.chip.answers = false;
    rest(200ms);
    b.chip.forget();
    b.chip.answers = true;
    b.chip.packets = true;
    CHECK(until([&] { return b.box.out(); }, 20'000ms));
    CHECK(b.chip.table() == chip::BandTable{});
}

void the_chip_keeps_its_bands_open() {
    WithWr12 b;
    b.chip.keeps_block = false;
    b.box.plug_in();
    CHECK(until([&] { return b.words() == "One moment"; }, 5000ms));
    rest(3000ms);
    // Then there is no 2 m, as nobody could promise anything.
    CHECK_EQ(b.box.count("AT+INIT") + b.box.count("AT+BYPASS=0"), 0u);
    b.nobody_may_send();
}

void the_updater() {
    WithWr12 b;
    App system("Nobody");
    b.box.plug_in();
    b.on_two_metres();
    CHECK(!system.radio.wait(Door::change, "firmware_mode", {{"on", true}}).ok);
    CHECK(b.box.out());
    CHECK(b.tune(twenty_metres));
    CHECK(
        until([&] { return system.radio.wait(Door::change, "firmware_mode", {{"on", true}}).ok; }, 20'000ms));
    CHECK(!b.box.out());
}

// ---- The program stands still, or ends

// Somebody holds the hand microphone's button meanwhile. After a second the chip has its own bands again, and
// only 5.06 MHz and no power are left.
void it_stands_still() {
    WithWr12 b;
    b.may_hang = true;
    b.box.plug_in();
    b.on_two_metres();
    CHECK(until([&] { return b.others.place()["vfos"]["A"]["hz"] == two_metres; }));
    b.radio.freeze(true);
    b.chip.hand_mic = true;
    hang(1500ms);
    CHECK(b.box.out() && b.chip.table() != chip::BandTable{});
    CHECK_EQ(b.chip.word(1), 5'060'000u);
    CHECK_EQ(b.watts(), 0.0);
    b.radio.freeze(false);
    CHECK(until([&] { return !b.box.out(); }, 1000ms));
    b.chip.hand_mic = false;
    CHECK(b.gets("Listening"));
    CHECK(b.chip.table() == chip::BandTable{});

    // For so long that systemd kills it.
    b.radio.freeze(true);
    hang(1500ms);
    b.radio.end(SIGKILL);
    CHECK_EQ(std::system(OX62_RADIO " --key-up"), 0);
    CHECK(!b.box.out());
    b.radio.start();
    CHECK(b.gets("Listening"));
}

void it_ends() {
    WithWr12 b;
    b.box.plug_in();
    b.on_two_metres();
    CHECK(until([&] { return b.others.place()["vfos"]["A"]["hz"] == two_metres; }));
    CHECK_EQ(b.radio.end(SIGTERM), 0);
    CHECK(!b.box.out());
    b.promise();
    b.radio.start();
    CHECK(b.gets("Listening"));  // where it was left

    // Switched off with its button, up there, and the WR12 is packed away before the next start.
    b.chip.power_button = true;
    CHECK(until([&] { return b.others.switched_off == 1; }, 5000ms));
    b.chip.power_button = false;
    CHECK(until([&] { return !b.box.out(); }, 1000ms));
    CHECK(until([&] { return !b.others.place().value("wr12_out", false); }));
    b.radio.end(SIGTERM);
    b.box.pull_out();
    b.radio.start();
    CHECK(b.gets("Not in use"));
    CHECK(b.wr12()["question"].is_null());
    // Nothing hears 2 m any more, so the dial goes back.
    CHECK(b.may_send());
    CHECK_EQ(b.display.state("hz"), twenty_metres);
}

// Pulled out first, so 20 m is heard, and then killed for so long that the chip has its own bands again. All
// that while somebody holds the hand microphone's button.
void killed_after_it_was_pulled_out() {
    WithWr12 b;
    b.hf_is_heard = b.may_hang = true;
    b.box.plug_in();
    b.on_two_metres();
    b.box.pull_out();
    CHECK(until([&] { return b.chip.word(1) == twenty_metres; }, 20'000ms));
    b.chip.hand_mic = true;
    rest(300ms);
    b.radio.end(SIGKILL);
    CHECK_EQ(std::system(OX62_RADIO " --key-up"), 0);
    hang(1500ms);
    CHECK(b.chip.table() != chip::BandTable{});
    b.promise();
    b.radio.start();
    CHECK(until([&] { return !b.words().empty(); }, 10'000ms));
    rest(1000ms);
    CHECK_EQ(b.chip.word(1), 5'060'000u);
    CHECK_EQ(b.watts(), 0.0);
    b.chip.hand_mic = false;
    CHECK(until([&] { return b.chip.table() == chip::BandTable{}; }, for_the_table));
    CHECK(until([&] { return b.chip.word(1) == twenty_metres; }));
    b.nobody_may_send();
}

// Killed because the chip's wires hang, so --key-up waits for them as well. The WR12 mustn't wait for that.
void killed_while_the_chip_hangs() {
    WithWr12 b;
    b.may_hang = true;
    b.box.plug_in();
    b.on_two_metres();
    b.radio.end(SIGKILL);
    b.chip.hangs = true;
    // systemd gives it this long.
    std::ignore = std::system("timeout 3 " OX62_RADIO " --key-up");
    b.chip.hangs = false;
    CHECK(!b.box.out());
    b.radio.start();
    CHECK(until([&] { return b.chip.table() == chip::BandTable{}; }, for_the_table));
    b.nobody_may_send();
}

// Killed after the WR12 heard its nth command, for each n from being plugged in to coming back from 2 m.
// systemd runs --key-up then, and starts it again.
void killed(size_t from, size_t to) {
    WithWr12 b;
    b.box.plug_in();
    for (size_t n = from; n <= to; ++n) {
        CHECK(b.radio.end(SIGKILL) == 0);
        CHECK_EQ(std::system(OX62_RADIO " --key-up"), 0);
        const size_t before = b.box.count();
        b.radio.start();
        // A person who turns to 2 m as soon as it goes, and back.
        const auto heard = [&] { return b.box.count() - before; };
        const auto end = FakeChip::Clock::now() + 25s;
        bool there = false;
        while (heard() < n && FakeChip::Clock::now() < end) {
            if (!there)
                there = b.tune(two_metres);
            else if (b.box.out())
                b.tune(twenty_metres);
            rest(2ms);
        }
        CHECK(heard() >= n);
    }
    b.radio.end(SIGKILL);
    const bool was_out = b.box.out();
    CHECK_EQ(std::system(OX62_RADIO " --key-up"), 0);
    if (was_out) CHECK(!b.box.out());
    b.promise();
    // The WR12 doesn't answer the last words either: whoever starts next knows that it may be out.
    b.radio.start();
    until([&] { return b.tune(two_metres); }, 20'000ms);
    CHECK(b.gets("Listening"));
    b.box.has({"AT+", 0, "", -1, false});
    b.promise();
    b.radio.end(SIGKILL);
    CHECK_EQ(std::system(OX62_RADIO " --key-up"), 0);
    CHECK(b.box.out());
    // And for so long that the chip has its own bands again.
    b.may_hang = true;
    hang(1500ms);
    b.radio.start();
    CHECK(until([&] { return !b.words().empty(); }, 10'000ms));
    b.tune(twenty_metres);
    rest(1500ms);
    CHECK(b.box.out());
    b.nobody_may_send();
    b.box.behaves();
    CHECK(b.may_send(40'000ms));
    CHECK(!b.box.out());
}
void killed_1() {
    killed(1, 5);
}
void killed_2() {
    killed(6, 10);
}
void killed_3() {
    killed(11, 15);
}
}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::vector<void (*)()>> parts{
        {there_and_back, while_somebody_sends, vox_and_the_key, with_rx_only},
        {asked_once, pulled_out_while_it_listens, it_ends, the_updater},
        {it_hangs_or_says_error, it_answers_late, the_chip_goes, the_chip_keeps_its_bands_open},
        {killed_1},
        {killed_2},
        {killed_3, killed_while_the_chip_hangs},
        {plugged_in_while_it_sends, it_stands_still, killed_after_it_was_pulled_out}};
    const size_t part = argc > 1 ? std::stoul(argv[1]) : 0;
    for (const auto test : parts.at(part)) {
        if (std::getenv("ONE") && test != parts[part][std::stoul(std::getenv("ONE"))]) continue;
        const int before = check_failures;
        test();
        if (check_failures != before)
            std::fprintf(stderr, "^ in the test before this line, part %zu\n", part);
    }
    return checks_failed();
}
