// What is kept on the card, without any sound.
#include <cmath>
#include <filesystem>
#include <fstream>

#include "check.hpp"
#include "common/bus.hpp"
#include "common/paths.hpp"
#include "messages.hpp"
#include "recordings.hpp"
#include "speech.hpp"
#include "wav.hpp"

using namespace ox;
namespace fs = std::filesystem;

template <class Fn>
static std::string refusal(Fn fn) {
    try {
        fn();
    } catch (const Refused& e) {
        return e.what();
    }
    return "";
}

static std::string bytes_of(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
static void write(const std::string& path, const std::string& bytes) {
    std::ofstream(path, std::ios::binary) << bytes;
}

static void sound_files(const std::string& dir) {
    const std::string path = dir + "/a.wav";
    std::vector<int16_t> samples(30000);
    for (size_t i = 0; i < samples.size(); ++i) samples[i] = static_cast<int16_t>(i);
    {
        WavWriter w(path, 24000, "a note");
        w.add(samples);
        // Whole at any moment, not only at the end.
        CHECK(std::fabs(WavReader::open(path)->seconds() - 1.25) < 1e-6);
    }
    auto r = WavReader::open(path);
    CHECK(r.has_value());
    CHECK_EQ(r->rate(), 24000);
    CHECK_EQ(r->note(), "a note");
    const auto all = r->read_all();
    CHECK_EQ(all.size(), samples.size());
    CHECK_EQ(all[12345], 12345 / 32768.0f);
    r->go_to(1.0);
    std::vector<float> one(1);
    CHECK_EQ(r->read(one), 1u);
    CHECK_EQ(one[0], 24000 / 32768.0f);
    r->go_to(99);
    CHECK_EQ(r->read(one), 0u);
    // Never over a file that is there.
    CHECK(refusal([&] { WavWriter(path, 24000, ""); }) != "");

    // Cut off halfway: the lengths are old, and there is half a sample at the end.
    const std::string whole = bytes_of(path);
    std::string cut = whole + "xyz";
    const size_t at = cut.find("data") + 4;
    cut.replace(at, 4, std::string(4, '\0'));
    write(path, cut);
    CHECK_EQ(WavReader::open(path)->seconds(), 0);
    CHECK(make_whole(path));
    CHECK_EQ(WavReader::open(path)->read_all().size(), samples.size() + 1);
    CHECK_EQ(WavReader::open(path)->note(), "a note");

    // Anything else in that folder, on purpose or not.
    for (size_t length = 0; length < 60; ++length) {
        write(path, whole.substr(0, length));
        CHECK(!WavReader::open(path) || length >= at + 4);
        make_whole(path);
    }
    for (size_t i = 0; i < at + 4; ++i)
        for (const char c : {'\0', '\x7f', '\xff'}) {
            std::string bad = whole;
            bad[i] = c;
            write(path, bad);
            if (auto odd = WavReader::open(path)) CHECK(odd->read_all().size() <= bad.size());
        }
}

static void five_messages() {
    Messages m;
    CHECK_EQ(m.list().size(), 5u);
    CHECK_EQ(m.at(1).name, "CQ");
    CHECK_EQ(m.at(1).repeat, false);
    CHECK_EQ(m.at(5).name, "My own");
    CHECK_EQ(m.at(5).seconds, 0);
    CHECK_EQ(refusal([&] { m.voice(1); }), "This message is empty. Hold to record it.");
    for (const int n : {0, 6, -1}) {
        CHECK(refusal([&] { m.change(n, {{"name", "x"}}); }) != "");
        CHECK(refusal([&] { m.forget_voice(n); }) != "");
        CHECK(refusal([&] { m.keep_voice(n, {0.1f}); }) != "");
    }

    m.change(2, {{"name", "Réponse"}, {"text", "{to} de {my} k"}, {"repeat", true}, {"wait_s", 3}});
    m.keep_voice(3, std::vector<float>(48000, 0.25f));
    // All of it or nothing.
    CHECK(refusal([&] { m.change(2, {{"name", "Other"}, {"wait_s", 2}}); }) != "");
    CHECK(refusal([&] { m.change(2, {{"text", std::string(65, 'E')}}); }) != "");
    CHECK(refusal([&] { m.change(2, {{"text", "CQ {CALL}"}}); }) != "");
    CHECK(refusal([&] { m.change(2, {{"text", "CQ; SK"}}); }) != "");
    CHECK(refusal([&] { m.change(2, {{"text", 5}}); }) != "");
    CHECK(refusal([&] { m.change(2, {{"name", "   "}}); }) != "");
    CHECK(refusal([&] { m.change(2, {{"name", "Thirteen char"}}); }) != "");
    CHECK(refusal([&] { m.change(2, {{"wait_s", 301}}); }) != "");

    Messages again;
    CHECK_EQ(again.at(2).name, "Réponse");
    CHECK_EQ(again.at(2).text, "{TO} DE {MY} K");
    CHECK_EQ(again.at(2).repeat, true);
    CHECK_EQ(again.at(2).wait_s, 3);
    CHECK_EQ(again.at(3).seconds, 2);
    CHECK(again.at(3).recorded > 1700000000);
    CHECK(std::fabs(again.voice(3)[100] - 0.25f) < 0.001f);
    again.forget_voice(3);
    CHECK_EQ(Messages().at(3).seconds, 0);

    // A damaged file costs what is damaged, and never sends something else than it says.
    write(paths::data("messages/messages.json"), R"([{"name":"Mine"},{"text":"A\u0000B"},5])");
    write(paths::data("messages/3.wav"), "RIFF");
    Messages damaged;
    CHECK_EQ(damaged.at(1).name, "Mine");
    CHECK_EQ(damaged.at(2).text, "{TO} DE {MY} {MY} K");
    CHECK_EQ(damaged.at(3).seconds, 0);
    write(paths::data("messages/messages.json"), "[{");
    CHECK_EQ(Messages().at(1).text, "CQ CQ DE {MY} {MY} K");
}

static void filled_in() {
    const Names me{"n0call/p", "m0abc", "Sam"};
    CHECK_EQ(Messages::fill_in("CQ DE {MY} {MY} K", me), "CQ DE N0CALL/P N0CALL/P K");
    CHECK_EQ(Messages::fill_in("{TO} UR {RST} {NAME}", me), "M0ABC UR 599 SAM");
    CHECK_EQ(refusal([] { Messages::fill_in("CQ DE {MY}", {}); }),
             "Add your callsign first, in Settings, System.");
    CHECK_EQ(refusal([] { Messages::fill_in("{TO} DE {MY}", {"N0CALL", "", ""}); }),
             "Their callsign is missing.");
    CHECK_EQ(refusal([&] { Messages::fill_in("  ", me); }), "This message is empty. Hold to type it.");
    // What is filled in isn't looked at again, and can't bring in anything that isn't Morse.
    CHECK(refusal([] { Messages::fill_in("{TO}", {"N0CALL", "{MY}", ""}); }) != "");
    CHECK(refusal([] { Messages::fill_in("{TO}", {"N0CALL", "A\nB", ""}); }) != "");
}

static void speech() {
    constexpr int rate = 24000;
    std::vector<float> s(3 * rate);
    for (size_t i = 0; i < s.size(); ++i) {
        const double t = static_cast<double>(i) / rate;
        const bool talking = t > 1 && t < 2;
        s[i] = static_cast<float>(0.02 * std::sin(2 * M_PI * 40 * t) +
                                  (talking ? 0.1 * std::sin(2 * M_PI * 1000 * t) : 0));
    }
    const auto clean = clean_speech(s, rate);
    // A second of talking, and a tenth on either side.
    CHECK(std::abs(static_cast<int>(clean.size()) - rate * 12 / 10) < rate / 50);
    CHECK(std::fabs(level_db(clean) - 20 * std::log10(0.8)) < 0.1);
    CHECK(level_db(std::span(clean).first(rate / 20)) < -40);
    // Only hum isn't speech, and neither is nothing.
    CHECK(clean_speech(std::vector<float>(s.begin(), s.begin() + rate / 2), rate).empty());
    CHECK(clean_speech({}, rate).empty());
    CHECK(clean_speech(std::vector<float>(rate), rate).empty());

    auto louder = clean;
    change_level(louder, 10);
    CHECK(level_db(louder) <= 20 * std::log10(0.8) + 1e-6);
    auto softer = clean;
    change_level(softer, -20);
    CHECK(std::fabs(level_db(softer) - level_db(clean) + 20) < 0.01);
    auto same = clean;
    change_level(same, 0);
    CHECK(same == clean);
}

static void recordings() {
    const std::string dir = paths::data("recordings");
    fs::create_directories(dir);
    const std::string note = R"({"time":1798675445,"hz":14205000,"mode":"usb","was":"20m"})";
    WavWriter(dir + "/new.wav", 24000, note).add(std::vector<int16_t>(12000));
    WavWriter(dir + "/odd.wav", 8000, R"({"time":"x","hz":[],"extra":1})").add(std::vector<int16_t>(8));
    write(dir + "/broken.wav", "not sound");
    write(dir + "/.hidden.wav", "");
    write(dir + "/notes.txt", "");
    write(paths::data("secret.wav"), "");
    fs::create_symlink(paths::data("secret.wav"), dir + "/link.wav");
    fs::create_directory(dir + "/folder.wav");

    Loop loop;
    Recordings r(loop, [] {}, [](const std::string&) {});
    const json list = r.list();
    CHECK_EQ(list[0]["file"], "new.wav");
    CHECK_EQ(list[0]["hz"], 14205000);
    CHECK_EQ(list[0]["seconds"], 0.5);
    CHECK_EQ(list[0]["name"], "20m");
    CHECK_EQ(list[0]["was"], "20m");
    CHECK_EQ(list[0]["note"], "");
    for (const auto& one : list) {
        CHECK(one["time"].is_number() && one["hz"].is_number() && one["name"].is_string());
        CHECK(one["file"] != "notes.txt" && one["file"] != "folder.wav" && one["file"] != ".hidden.wav");
    }
    CHECK_EQ(refusal([&] { Recordings::open("broken.wav"); }), "This recording is damaged.");
    for (const std::string bad : {"", ".", "..", "../secret.wav", "/etc/passwd", "link.wav", "folder.wav",
                                  ".hidden.wav", "notes.txt", "no.wav", "recordings/new.wav"}) {
        CHECK_EQ(refusal([&] { r.remove(bad); }), "There is no such recording.");
        CHECK_EQ(refusal([&] { r.change(bad, "", ""); }), "There is no such recording.");
        CHECK_EQ(refusal([&] { r.add(bad, {}, 0, "", ""); }), "There is no such recording.");
        CHECK_EQ(refusal([&] { Recordings::open(bad); }), "There is no such recording.");
    }
    CHECK_EQ(refusal([&] { r.remove(std::string("new.wav\0/../x.wav", 17)); }),
             "There is no such recording.");
    CHECK(fs::exists(paths::data("secret.wav")));
    r.remove("new.wav");
    CHECK(!fs::exists(dir + "/new.wav"));
    r.remove("broken.wav");
}

// Your own name and note, in the file itself.
static void names_and_notes() {
    const std::string dir = paths::data("recordings"), path = dir + "/a.wav";
    const std::vector<int16_t> sound(24000, 1234);
    WavWriter(path, 24000, R"({"time":1798675445,"hz":14205000,"mode":"usb","was":"20m"})").add(sound);
    const auto recorded = fs::last_write_time(path) - std::chrono::hours(5);
    fs::last_write_time(path, recorded);

    Loop loop;
    int changes = 0;
    Recordings r(loop, [&] { ++changes; }, [](const std::string&) {});
    const auto row = [&] {
        for (const auto& one : r.list())
            if (one["file"] == "a.wav") return one;
        return json();
    };
    r.change("a.wav", " Café \"Ω\" ", "Clear, with a little fading");
    CHECK_EQ(changes, 1);
    // Anybody who gets the file gets them too.
    fs::copy_file(path, dir + "/copy.wav");
    CHECK(WavReader::open(dir + "/copy.wav")->note().find("Clear, with a little fading") !=
          std::string::npos);
    fs::remove(dir + "/copy.wav");
    CHECK_EQ(row()["name"], "Café \"Ω\"");
    CHECK_EQ(row()["was"], "20m");
    CHECK_EQ(row()["note"], "Clear, with a little fading");
    CHECK_EQ(row()["hz"], 14205000);
    CHECK(fs::last_write_time(path) == recorded);
    CHECK(WavReader::open(path)->read_all() == std::vector<float>(24000, 1234 / 32768.0f));

    // As long as they may be, in letters of four bytes, and back again.
    std::string name, note;
    for (int i = 0; i < 31; ++i) name += "\xf0\x9f\x93\xbb";
    for (int i = 0; i < 63; ++i) note += "\xf0\x9f\x93\xbb";
    r.change("a.wav", name, note);
    CHECK_EQ(row()["name"], name);
    CHECK_EQ(row()["note"], note);
    CHECK(refusal([&] { r.change("a.wav", name + "x", ""); }) != "");
    CHECK(refusal([&] { r.change("a.wav", "", note + "x"); }) != "");
    CHECK(refusal([&] { r.change("a.wav", "two\nlines", ""); }) != "");
    CHECK_EQ(row()["name"], name);
    r.change("a.wav", "", "");
    CHECK_EQ(row()["name"], "20m");
    CHECK(fs::last_write_time(path) == recorded);
    r.remove("a.wav");
}

// One that the web page brought in, called by the radio's own time.
static void added_from_elsewhere() {
    const std::string dir = paths::data("recordings"), web = paths::data("web");
    fs::create_directories(web);
    write(dir + "/.adding.wav", "half");
    WavWriter(web + "/phone.wav", 24000, "").add(std::vector<int16_t>(48000, -77));
    write(web + "/text.wav", "not sound");
    WavWriter(web + "/long.wav", 1000, "").add(std::vector<int16_t>(602 * 1000));
    Loop loop;
    int changes = 0;
    std::string trouble;
    Recordings r(loop, [&] { ++changes; }, [&](const std::string& s) { trouble = s; });
    CHECK(!fs::exists(dir + "/.adding.wav"));
    const Tuned tuned{7100000, "lsb", "", 2 * 3600};
    CHECK_EQ(refusal([&] { r.add("text.wav", tuned, 0, "", ""); }), "That isn't a sound file.");
    CHECK(refusal([&] { r.add("long.wav", tuned, 0, "", ""); }) != "");
    CHECK(refusal([&] { r.add("phone.wav", tuned, 0, std::string(32, 'x'), ""); }) != "");
    // 31 December 2026, 23:30 UTC, twice. In the radio's own time it's the new year.
    for (int i = 1; i <= 2; ++i) {
        r.add("phone.wav", tuned, 1798759800, "From my phone", "In the kitchen");
        for (int n = 0; n < 500 && changes < i; ++n) sd_event_run(loop.raw(), 10'000);
    }
    CHECK_EQ(changes, 2);
    CHECK_EQ(trouble, "");
    json list = json::array();
    const json all = r.list();
    for (const json& one : all)
        if (one["time"] == 1798759800) list.push_back(one);
    CHECK_EQ(list.size(), 2u);
    CHECK_EQ(list[0]["file"], "2027-01-01 0130 7100 LSB.wav");
    CHECK_EQ(list[1]["file"], "2027-01-01 0130 7100 LSB 2.wav");
    CHECK_EQ(list[0]["name"], "From my phone");
    CHECK_EQ(list[0]["was"], "");
    CHECK_EQ(list[0]["seconds"], 2);
    CHECK(Recordings::open(list[0]["file"]).read_all() == std::vector<float>(48000, -77 / 32768.0f));
}

static void the_past() {
    Past p;
    CHECK(p.between(p.ago(5), p.now()).empty());
    std::vector<int16_t> s(Past::rate);
    for (int second = 0; second < 90; ++second) {
        std::fill(s.begin(), s.end(), static_cast<int16_t>(second));
        p.add(s);
    }
    const auto five = p.between(p.ago(5), p.now());
    CHECK_EQ(five.size(), 5u * Past::rate);
    CHECK_EQ(five.front(), 85);
    CHECK_EQ(five.back(), 89);
    const auto all = p.between(0, UINT64_MAX);
    CHECK_EQ(all.size(), 60u * Past::rate);
    CHECK_EQ(all.front(), 30);
    CHECK_EQ(p.ago(1000), p.ago(60));
    CHECK_EQ(p.ago(-1), p.now());
}

// Where the receiver was away: silence of the same length to hear, but no more than half a second in a file.
static void holes_in_the_past() {
    Past p;
    const auto hear = [&](int seconds, int16_t what) {
        p.add(std::vector<int16_t>(static_cast<size_t>(seconds) * Past::rate, what));
    };
    hear(10, 1);
    for (int i = 0; i < 200; ++i) p.add_hole(Past::rate / 10);
    hear(5, 2);
    p.add_hole(Past::rate / 4);
    CHECK_EQ(p.holes().size(), 2u);
    CHECK_EQ(p.now() - p.holes()[0].from, 25u * Past::rate + Past::rate / 4);
    CHECK_EQ(p.now() - p.holes()[0].to, 5u * Past::rate + Past::rate / 4);
    CHECK_EQ(p.between(p.ago(60), p.now()).size(), 35u * Past::rate + Past::rate / 4);

    const auto file = p.for_file(p.ago(60), p.now());
    CHECK_EQ(file.size(), 15u * Past::rate + Past::rate * 3 / 4);
    CHECK_EQ(std::count(file.begin(), file.end(), 1), 10 * Past::rate);
    CHECK_EQ(std::count(file.begin(), file.end(), 2), 5 * Past::rate);
    CHECK_EQ(file[10 * Past::rate], 0);
    CHECK_EQ(file[10 * Past::rate + Past::rate / 2], 2);
    // From inside a hole, or until inside one.
    CHECK_EQ(p.for_file(p.ago(6), p.now()).size(), 5u * Past::rate + Past::rate * 3 / 4);
    CHECK_EQ(p.for_file(p.ago(60), p.ago(25)).size(), 10u * Past::rate + Past::rate / 4);

    hear(40, 3);
    CHECK_EQ(p.now() - p.holes()[0].from, 60u * Past::rate);
    hear(60, 3);
    CHECK(p.holes().empty());
}

int main() {
    const std::string dir = paths::data("test");
    fs::create_directories(dir);
    sound_files(dir);
    five_messages();
    filled_in();
    speech();
    the_past();
    holes_in_the_past();
    recordings();
    names_and_notes();
    added_from_elsewhere();
    return checks_failed();
}
