// What the person hears, and what is recorded.
#include <ctime>
#include <filesystem>

#include "common/paths.hpp"
#include "table.hpp"
#include "wav.hpp"

using namespace ox;

// Beeps come out of the speaker, never on the air, and never while something listens to the receiver.
static void beeps(Table& t) {
    const auto beep = [&] { t.sound.ask(Door::listen, "beep", {{"kind", "press"}}); };
    size_t from = t.card.count();
    const size_t air = t.air.count();
    t.radio.plays.clear();
    beep();
    CHECK(t.wait(2000, [&] { return t.radio.plays == std::vector<std::string>{"linux", "receiver"}; }));
    t.wait(100);
    const auto length = static_cast<double>(loud_part(between(t.card.heard(), from, SIZE_MAX)).length());
    CHECK(length > 0.03 * ears_rate && length < 0.05 * ears_rate);

    // While a decoder listens.
    from = t.card.count();
    {
        Listener decoder("ox62.radio", 12000, [](std::span<const float>) {});
        t.wait(300);
        beep();
        t.wait(400);
    }
    CHECK_EQ(t.radio.plays.size(), 2u);
    // While a message goes out, and just before: the press that sends a message beeps too.
    t.wait(200);
    beep();
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
    size_t on = 0;
    CHECK(t.wait(3000, [&] { return !t.radio.state["sending"].is_null() && (on = t.card.count()); }));
    for (int i = 0; i < 5; ++i) beep(), t.wait(100);
    CHECK(t.idle());
    // While something else is sent, that Sound has nothing to do with.
    t.radio.plays.clear();
    t.radio.start({{"why", "digital"}}, {});
    const size_t other = t.card.count();
    for (int i = 0; i < 5; ++i) beep(), t.wait(100);
    t.radio.stop_sending();
    CHECK(silent(between(t.card.heard(), other, t.card.count())));
    const auto heard = t.card.heard();
    CHECK(silent(between(heard, on, on + ears_rate / 20)));

    // Off is off.
    t.settings.set({{"sound.beeps", false}});
    t.wait(200);
    beep();
    t.wait(300);
    CHECK(t.radio.plays.empty());
    t.settings.set({{"sound.beeps", true}});

    // Over all of that, only the message was ever played to ox62.send.
    const auto sent = t.air.heard();
    const Loud loud = loud_part(between(sent, air, SIZE_MAX), 0.001f);
    CHECK(loud.length() < 1.8 * ears_rate);
}

// Something else in Linux plays to the person, like Morse practice, while Radio is asked to send.
static void speaker_lets_go(Table& t) {
    Player practice(t.loop, "ox62.speaker", 48000, [at = 0.0](std::span<float> room) mutable {
        for (float& s : room) s = static_cast<float>(0.3 * std::sin(at += 0.1));
        return room.size();
    });
    const auto heard_since = [&](size_t from) { return !silent(between(t.card.heard(), from, SIZE_MAX)); };
    size_t from = t.card.count();
    CHECK(t.wait(2000, [&] { return heard_since(from); }));
    t.on = 0;
    t.radio.start({{"why", "digital"}}, {});
    // It really does wait, and not for the 300 ms that end in no sending at all.
    CHECK(t.wait(290, [&] { return !t.radio.state["sending"].is_null(); }));
    CHECK(t.wait(1000, [&] { return t.on; }));
    t.wait(1000);
    t.radio.stop_sending();
    const size_t off = t.card.count();
    CHECK(t.on > 0 && silent(between(t.card.heard(), t.on, off)));
    // And comes back by itself.
    CHECK(t.wait(2000, [&] { return heard_since(off); }));

    // If Sound dies, the wire goes with it: without Sound nobody would let go of it.
    t.sound.kill();
    t.wait(300);
    from = t.card.count();
    t.wait(500);
    CHECK(!heard_since(from));
    t.radio.set({{"speaker", "receiver"}});
    t.sound.start();
    CHECK(t.wait(2000, [&] { return heard_since(from); }));
}

// Without Radio's word, nothing is ever connected to the chip.
static void radio_wont_lend(Table& t) {
    CHECK(t.wait(2000, [&] { return t.radio.state["speaker"] == "receiver"; }));
    t.radio.refuse_speaker = "No.";
    const size_t from = t.card.count();
    CHECK(t.sound.ask(Door::listen, "play", {{"message", 1}}).ok);
    CHECK(t.wait(4000, [&] { return t.state()["playing"].is_null(); }));
    CHECK(silent(between(t.card.heard(), from, SIZE_MAX)));
    t.radio.refuse_speaker.clear();
}

static void recordings(Table& t) {
    Player receiver(t.loop, "pretend.receiver", 48000, [at = 0.0](std::span<float> room) mutable {
        for (float& s : room) s = static_cast<float>(0.3 * std::sin(2 * M_PI * 600 * (at += 1.0 / 48000)));
        return room.size();
    });
    const auto find = [&](const std::string& file) {
        for (const auto& r : t.sound.ask(Door::look, "recordings").value)
            if (r["file"] == file) return r;
        return json(nullptr);
    };
    const Answer first = t.sound.ask(Door::listen, "record", {{"seconds", 1.0}});
    CHECK(first.ok);
    const std::string file = first.value["file"];
    CHECK(file.ends_with(" 14205 USB.wav"));
    CHECK_EQ(t.sound.ask(Door::listen, "record").error, "It's already recording.");
    CHECK(t.wait(3000, [&] { return t.state()["recording"].is_null(); }));
    CHECK_EQ(find(file)["seconds"], 1.0);
    CHECK_EQ(find(file)["mode"], "usb");

    // Its file is called by the radio's own time, once System says what that is.
    {
        Bus bus(t.loop);
        Service system(bus, "System");
        bool told = false;
        system.look("clock", [&](const json&, const Caller&) -> json {
            told = true;
            return {{"offset_s", 5 * 3600 + 1800}};
        });
        system.start();
        CHECK(t.wait(3000, [&] { return told; }));
        t.wait(300);
        const std::string there = t.sound.ask(Door::listen, "record", {{"last_s", 3}}).value["file"];
        const auto called = [&](std::time_t ago) {
            const std::time_t at = std::time(nullptr) + 5 * 3600 + 1800 - ago;
            char when[24];
            std::strftime(when, sizeof when, "%Y-%m-%d %H%M", std::gmtime(&at));
            return there.starts_with(when);
        };
        CHECK(called(0) || called(5));  // the minute may just have begun
    }

    // Pressed by a person: the 5 seconds before are in it too. Then it crashes, and everything up to then is
    // there.
    t.wait(5500);
    const std::string cut = t.sound.ask(Door::listen, "record").value["file"];
    CHECK(cut != file);
    t.wait(2500);
    t.sound.kill();
    t.sound.start();
    CHECK(t.state()["recording"].is_null());
    const double seconds = find(cut)["seconds"];
    CHECK(seconds > 7.0 && seconds < 7.7);
    // Its length says all that is in the file, beside what stands before the sound.
    CHECK(std::fabs(find(cut)["bytes"].get<double>() - seconds * 48000) < 1200);
    auto wav = WavReader::open(paths::data("recordings/" + cut));
    CHECK(wav.has_value());
    const auto all = wav->read_all();
    CHECK(level_of(std::span(all).subspan(4800, 144000), 600, 24000) > 0.28f);

    // A person gives it a name, and no other program does.
    const json words{{"file", cut}, {"name", "DL0CALL"}, {"note", "Loud and clear"}};
    CHECK(t.sound.ask(Door::change, "recording_change", words).ok);
    CHECK_EQ(find(cut)["name"], "DL0CALL");
    CHECK_EQ(find(cut)["note"], "Loud and clear");
    CHECK_EQ(find(cut)["seconds"], seconds);
    {
        Bus bus(t.loop);
        Service digital(bus, "Digital");
        digital.start();
        Client other(bus, "Sound");
        int refused = 0;
        for (const char* what : {"recording_change", "recording_add", "recording_delete"})
            other.change(what, {{"file", cut}, {"name", "Q0ABC"}, {"note", ""}},
                         [&](const Answer& a) { refused += a.error == "That isn't for this program."; });
        CHECK(t.wait(2000, [&] { return refused == 3; }));
    }
    CHECK_EQ(find(cut)["name"], "DL0CALL");

    // Played to the person, from somewhere in the middle, and gone when it's deleted.
    const size_t from = t.card.count();
    CHECK(t.sound.ask(Door::listen, "play", {{"file", cut}, {"from_s", seconds - 0.5}}).ok);
    CHECK_EQ(t.state()["playing"]["file"], cut);
    CHECK(t.wait(3000, [&] { return t.state()["playing"].is_null(); }));
    const auto length = static_cast<double>(loud_part(between(t.card.heard(), from, SIZE_MAX)).length());
    CHECK(std::fabs(length / ears_rate - 0.5) < 0.05);
    CHECK(t.sound.ask(Door::change, "recording_delete", {{"file", cut}}).ok);
    CHECK(find(cut).is_null());
    CHECK_EQ(t.sound.ask(Door::listen, "play", {{"file", "../messages/1.wav"}}).error,
             "There is no such recording.");
}

// What the Field guide lets you hear comes with the system, and isn't one of your recordings.
static void an_example(Table& t) {
    const std::string folder = paths::share("guide/examples");
    std::filesystem::create_directories(folder);
    {
        WavWriter wav(folder + "/rtty.wav", 12000, "");
        const std::vector<float> sound = tone(1000, 0.5, 12000);
        std::vector<int16_t> samples;
        for (const float v : sound) samples.push_back(static_cast<int16_t>(v * 32767));
        wav.add(samples);
    }
    const size_t from = t.card.count();
    CHECK(t.sound.ask(Door::listen, "play", {{"example", "rtty"}}).ok);
    CHECK_EQ(t.state()["playing"]["example"], "rtty");
    CHECK_EQ(t.state()["playing"]["of_s"], 0.5);
    CHECK(t.wait(3000, [&] { return t.state()["playing"].is_null(); }));
    const auto heard = loud_part(between(t.card.heard(), from, SIZE_MAX));
    CHECK(std::fabs(double(heard.length()) / ears_rate - 0.5) < 0.05);
    for (const char* bad : {"", "none", "../rtty", "/etc/passwd", "RTTY"})
        CHECK_EQ(t.sound.ask(Door::listen, "play", {{"example", bad}}).error, "There is no such example.");
}

// Hearing the last minute again, saving it, and recording from a moment in it.
static void the_last_minute(Table& t) {
    const auto play = [&](double hz) {
        bool done = false;
        Player p(t.loop, "pretend.receiver", 48000, Player::all_of(tone(hz, 1, 48000)), [&] { done = true; });
        CHECK(t.wait(4000, [&] { return done; }));
    };
    const auto first = [&](const std::vector<float>& s,
                           double hz) {  // the second it began to be heard, or 99
        for (size_t at = 0; at + 1200 <= s.size(); at += 1200)
            if (level_of(std::span(s).subspan(at, 1200), hz, 24000) > 0.2f)
                return static_cast<double>(at) / 24000;
        return 99.0;
    };
    const auto saved = [&](const json& file) {
        return WavReader::open(paths::data("recordings/" + file.get<std::string>()))->read_all();
    };
    t.wait(1000);  // so that there is no hole in it
    play(700);
    play(1100);
    const auto last = saved(t.sound.ask(Door::listen, "record", {{"last_s", 3}}).value["file"]);
    CHECK_EQ(last.size(), 3u * 24000);
    CHECK(first(last, 700) < 1.0 && first(last, 1100) > first(last, 700) + 0.9 && first(last, 1100) < 2.5);
    // As with `seconds`, a second is the least: nobody wants an empty file.
    for (const double few : {0.0, -5.0})
        CHECK_EQ(saved(t.sound.ask(Door::listen, "record", {{"last_s", few}}).value["file"]).size(), 24000u);

    // Back to it: heard on the speaker, up to the moment it was asked for, and then it's live again.
    size_t from = t.card.count();
    CHECK(t.sound.ask(Door::listen, "play", {{"back_s", 30}}).ok);
    CHECK(t.wait(500, [&] { return t.state()["playing"]["past"] == true; }));
    CHECK(t.state()["playing"]["behind_s"] > 3);
    CHECK(t.sound.ask(Door::listen, "play", {{"back_s", 1.7}}).ok);
    CHECK(t.wait(4000, [&] { return t.state()["playing"].is_null(); }));
    CHECK(t.wait(1000, [&] { return t.radio.state["speaker"] == "receiver"; }));
    CHECK(level_of(between(t.card.heard(), from, SIZE_MAX), 1100) > 0.01f);

    // Record from there on. What comes later is in it too.
    play(1500);
    CHECK(t.sound.ask(Door::listen, "play", {{"back_s", 2}}).ok);
    t.wait(300);
    const json file = t.sound.ask(Door::listen, "record").value["file"];
    CHECK(t.state()["playing"].is_null());
    CHECK(t.wait(1000, [&] { return t.radio.state["speaker"] == "receiver"; }));
    play(1900);
    CHECK(t.sound.ask(Door::listen, "record_stop").ok);
    const auto all = saved(file);
    CHECK(first(all, 1500) < 1.7 && first(all, 1900) > first(all, 1500) && first(all, 1900) < 4);
    CHECK_EQ(first(all, 1100), 99.0);

    // Listening back while it records: the recording has silence meanwhile.
    play(800);
    const json running = t.sound.ask(Door::listen, "record").value["file"];
    CHECK(t.sound.ask(Door::listen, "play", {{"back_s", 1.5}}).ok);
    CHECK(t.wait(4000, [&] { return t.state()["playing"].is_null(); }));
    CHECK(t.wait(1000, [&] { return t.radio.state["speaker"] == "receiver"; }));
    play(2300);
    CHECK(t.sound.ask(Door::listen, "record_stop").ok);
    const auto both = saved(running);
    const double again = first(both, 2300);
    CHECK(again > first(both, 800) + 2.4 && again < 99);
    const auto at = static_cast<size_t>((again - 1.3) * 24000);
    CHECK(silent(std::span(both).subspan(at, 24000)));

    // What the hand microphone said is a message, not something that was heard.
    t.record_voice(1700, 1, 4);
    const json back = t.state()["back"];
    CHECK(back["has_s"] > 10);
    CHECK(!back["holes"].empty());
    if (!back["holes"].empty()) {
        const json hole = back["holes"].back();
        CHECK(hole[0].get<double>() - hole[1].get<double>() > 1.2 && hole[1] < 2.0);
    }
    const auto minute = saved(t.sound.ask(Door::listen, "record", {{"last_s", 60}}).value["file"]);
    CHECK(first(minute, 2300) < 99);
    CHECK_EQ(first(minute, 1700), 99.0);

    // Tuning ends it.
    CHECK(t.sound.ask(Door::listen, "play", {{"back_s", 10}}).ok);
    CHECK(t.wait(500, [&] { return !t.state()["playing"].is_null(); }));
    t.radio.set({{"hz", 7100000}});
    CHECK(t.wait(500, [&] { return t.state()["playing"].is_null(); }));
}

// MCP may record, but not change what a person hears or stop what they record.
static void what_mcp_may(Table& t) {
    Bus bus(t.loop);
    Service mcp(bus, "Mcp");
    mcp.start();
    Client sound(bus, "Sound");
    const auto ask = [&](const char* action, const json& args = json::object()) {
        std::optional<Answer> answer;
        sound.listen(action, args, [&](const Answer& a) { answer = a; });
        CHECK(t.wait(5000, [&] { return answer.has_value(); }));
        return answer.value_or(Answer{});
    };
    const std::string no = "MCP can't do this. It's for the person who uses the radio.";
    const json file = ask("record", {{"last_s", 3}}).value["file"];
    CHECK(file.is_string());
    CHECK_EQ(ask("play", {{"file", file}}).error, no);
    CHECK_EQ(ask("play", {{"message", 1}}).error, no);
    CHECK_EQ(ask("play", {{"back_s", 10}}).error, no);
    CHECK_EQ(ask("beep").error, no);

    CHECK(t.sound.ask(Door::listen, "play", {{"back_s", 10}}).ok);
    CHECK_EQ(ask("record").error, no);
    CHECK_EQ(ask("play_stop").error, no);
    CHECK(!t.state()["playing"].is_null());
    CHECK(t.sound.ask(Door::listen, "play_stop").ok);

    CHECK(t.sound.ask(Door::listen, "record").ok);
    CHECK_EQ(ask("record_stop").error, no);
    CHECK(t.sound.ask(Door::listen, "record_stop").ok);
    CHECK(ask("record").ok);
    CHECK(ask("record_stop").ok);
}

static void pipewire_restarts(Table& t) {
    private_pipewire("--stop");
    t.wait(300);
    private_pipewire("--start");
    t.card.listen();
    t.wait(1000);
    const size_t from = t.card.count();
    CHECK(t.sound.ask(Door::listen, "play", {{"message", 1}}).ok);
    CHECK(t.wait(5000, [&] { return !silent(between(t.card.heard(), from, SIZE_MAX)); }));
    CHECK(t.wait(5000, [&] { return t.state()["playing"].is_null(); }));
    CHECK(t.idle());
}

// A headset is a place with a name like this. The sound goes there, and the wire to the chip stays free.
static void headset(Table& t) {
    // So that the silence at the end means something.
    CHECK(!silent(t.card.heard()));
    CHECK_EQ(
        std::system(
            "pw-cli create-node adapter '{ factory.name=support.null-audio-sink object.linger=1 "
            "node.name=bluez_output.pretend media.class=Audio/Sink audio.position=[FL,FR] }' >/dev/null"),
        0);
    CHECK(t.wait(3000, [&] { return t.state()["output"] == "headset"; }));
    CHECK(t.wait(1000, [&] { return t.radio.state["speaker"] == "nothing"; }));
    Ears ears(t.loop, "bluez_output.pretend");
    t.wait(500);
    const size_t from = t.card.count();
    {
        Player receiver(t.loop, "pretend.receiver", 48000, Player::all_of(tone(600, 1, 48000)));
        CHECK(t.wait(3000, [&] { return loud_part(ears.heard()).length() > ears_rate / 2; }));
    }
    const size_t before = ears.count();
    CHECK(t.sound.ask(Door::listen, "play", {{"message", 1}}).ok);
    CHECK(t.wait(4000, [&] { return t.state()["playing"].is_null(); }));
    CHECK(level_of(between(ears.heard(), before, ears.count()), 1000) > 0.01f);

    // Behind live for as long as you like: with a headset nothing is missed.
    CHECK(t.sound.ask(Door::listen, "play", {{"back_s", 1}}).ok);
    t.wait(1800);
    CHECK(t.state()["playing"]["behind_s"] > 0.7 && t.state()["playing"]["behind_s"] < 1.3);
    CHECK(t.sound.ask(Door::listen, "play_stop").ok);

    // Its microphone goes on the air while the person at the radio talks, and at no other time.
    CHECK_EQ(std::system("pw-loopback "
                         "--capture-props='{ node.name=pretend.mouth media.class=Audio/Sink }' "
                         "--playback-props='{ node.name=bluez_input.pretend media.class=Audio/Source }' "
                         ">/dev/null 2>&1 &"),
             0);
    t.wait(500);
    CHECK_EQ(t.state()["headset_mic"], false);
    t.settings.set({{"bluetooth.mic", true}});
    CHECK(t.wait(2000, [&] { return t.state()["headset_mic"] == true; }));
    Player mouth(t.loop, "pretend.mouth", 48000, Player::all_of(tone(440, 60, 48000)));
    t.wait(500);
    t.radio.start({{"why", "digital"}}, {});
    t.wait(500);
    t.radio.stop_sending();
    // The hand microphone's own button.
    t.radio.set({{"sending", {{"id", nullptr}, {"why", "talk"}, {"by", "radio"}}}});
    t.wait(500);
    t.radio.set({{"sending", nullptr}});
    CHECK(silent(between(t.card.heard(), from, SIZE_MAX)));
    const size_t talk = t.card.count();
    t.radio.start({{"why", "talk"}, {"by", "radio"}}, {});
    t.wait(700);
    t.radio.stop_sending();
    const float whole = level_of(between(t.card.heard(), talk + 14400, talk + 28800), 440);
    CHECK(whole > 0.05f);
    // It doesn't come in at full strength all at once.
    const std::vector<float> heard = t.card.heard();
    size_t first = talk;
    while (first < heard.size() && std::abs(heard[first]) < whole / 1000) ++first;
    CHECK(level_of(between(heard, first, first + ears_rate / 25), 440) < whole / 3);
    t.wait(300);
    CHECK(silent(between(t.card.heard(), t.off + ears_rate / 10, SIZE_MAX)));
    // Somebody lets go in the middle of that, and what is sent next has to be as loud as ever.
    t.radio.start({{"why", "talk"}, {"by", "radio"}}, {});
    t.wait(50);
    t.radio.stop_sending();
    t.wait(300);
    const size_t next = t.card.count();
    Player air(t.loop, "ox62.send", 48000, Player::all_of(tone(700, 1, 48000)));
    t.wait(900);
    CHECK(level_of(between(t.card.heard(), next + ears_rate / 2, next + ears_rate * 3 / 4), 700) > 0.4f);
}

int main() {
    std::filesystem::create_directories(paths::run(""));
    Table t;
    t.record_voice(1000, 1.5);
    beeps(t);
    speaker_lets_go(t);
    radio_wont_lend(t);
    recordings(t);
    an_example(t);
    the_last_minute(t);
    what_mcp_may(t);
    pipewire_restarts(t);
    headset(t);
    return checks_failed();
}
