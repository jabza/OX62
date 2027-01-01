// What Scanner has recorded for Watch, by a real Sound with a real PipeWire.
#include <cmath>
#include <filesystem>
#include <fstream>

#include "common/paths.hpp"
#include "table.hpp"
#include "wav.hpp"

using namespace ox;
namespace fs = std::filesystem;

namespace {
struct Scanner {
    explicit Scanner(Table& t) : t(t), bus(t.loop), me(bus, "Scanner"), sound(bus, "Sound") { me.start(); }
    // Empty when it was done, else what it was refused with.
    std::string ask(const std::string& action, const json& args) {
        std::optional<Answer> answer;
        sound.listen(action, args, [&](const Answer& a) { answer = a; });
        CHECK(t.wait(5000, [&] { return answer.has_value(); }));
        return answer && answer->ok ? "" : answer ? answer->error : "no answer";
    }
    std::string record(const std::string& file, double seconds, double before = 0) {
        return ask("watch_record",
                   {{"watch", "1000"}, {"file", file}, {"seconds", seconds}, {"before_s", before}});
    }
    Table& t;
    Bus bus;
    Service me;
    Client sound;
};

std::string path(const std::string& file) {
    return paths::data("watch/1000/") + file;
}
double seconds(const std::string& file) {
    const auto wav = WavReader::open(path(file));
    return wav ? wav->seconds() : -1;
}
bool about(double a, double b, double by) {
    return std::abs(a - b) <= by;
}

void records(Table& t) {
    fs::create_directories(paths::data("watch/1000"));
    auto scanner = std::make_unique<Scanner>(t);
    Player receiver(t.loop, "pretend.receiver", 48000, [at = 0.0](std::span<float> room) mutable {
        for (float& s : room) s = static_cast<float>(0.3 * std::sin(2 * M_PI * 600 * (at += 1.0 / 48000)));
        return room.size();
    });
    t.wait(2500);
    // Exactly so long, with what was heard just before.
    CHECK_EQ(scanner->record("1.wav", 3, 2), "");
    CHECK(t.wait(300, [&] { return seconds("1.wav") > 1.9; }));
    CHECK(t.wait(3000, [&] { return about(seconds("1.wav"), 3, 0.01); }));
    t.wait(300);
    CHECK(about(seconds("1.wav"), 3, 0.01));
    const auto sound = WavReader::open(path("1.wav"))->read_all();
    CHECK(!silent(std::span(sound).first(24000)) && !silent(std::span(sound).last(24000)));
    CHECK_EQ(scanner->record("1.wav", 3), "That recording is there already.");

    // Beside one of their own, which doesn't notice.
    const Answer own = t.sound.ask(Door::listen, "record");
    CHECK(own.ok);
    CHECK_EQ(scanner->record("2.wav", 60), "");
    t.wait(1000);
    CHECK_EQ(scanner->ask("watch_record_stop", json::object()), "");
    t.wait(200);
    CHECK(about(seconds("2.wav"), 1.1, 0.5));
    CHECK(t.state()["recording"].is_object());
    CHECK(t.sound.ask(Door::listen, "record_stop").ok);
    for (const json& r : t.sound.ask(Door::look, "recordings").value) CHECK(r["file"] != "2.wav");

    // Scanner is gone in the middle of one. Until then a button doesn't beep, as that would be a hole in it.
    t.settings.set({{"sound.beeps", true}});
    t.wait(200);
    t.radio.plays.clear();
    CHECK_EQ(scanner->record("3.wav", 60), "");
    CHECK(t.sound.ask(Door::listen, "beep", {{"kind", "press"}}).ok);
    t.wait(500);
    CHECK(t.radio.plays.empty());
    scanner.reset();
    t.wait(500);
    const double was = seconds("3.wav");
    t.wait(500);
    CHECK(was > 0 && seconds("3.wav") == was);
}

void plays_and_keeps(Table& t) {
    Scanner scanner(t);
    CHECK(t.sound.ask(Door::listen, "play", {{"watch", "1000"}, {"file", "1.wav"}, {"from_s", 1}}).ok);
    json now = t.state()["playing"];
    CHECK_EQ(now["watch"], "1000");
    CHECK_EQ(now["file"], "1.wav");
    CHECK(now["at_s"] >= 1 && now["of_s"] == 3.0);
    CHECK(t.wait(5000, [&] { return t.state()["playing"].is_null(); }));

    const auto keep = [&](const std::string& file) {
        return scanner.ask("watch_keep", {{"watch", "1000"},
                                          {"file", file},
                                          {"time", 1'798'750'800},
                                          {"hz", 7'100'000},
                                          {"mode", "lsb"},
                                          {"was", "Evening round"}});
    };
    CHECK_EQ(keep("1.wav"), "");
    json kept;
    CHECK(t.wait(5000, [&] {
        for (const json& r : t.sound.ask(Door::look, "recordings").value)
            if (r["hz"] == 7'100'000) kept = r;
        return !kept.is_null();
    }));
    CHECK_EQ(kept["name"], "Evening round");
    CHECK_EQ(kept["time"], 1'798'750'800);
    CHECK_EQ(kept["seconds"], 3.0);
    CHECK(fs::exists(path("1.wav")));
    CHECK_EQ(keep("9.wav"), "There is no such recording.");
}

// Nothing outside its folder, and nobody else.
void refuses(Table& t) {
    Scanner scanner(t);
    std::ofstream(paths::data("outside.wav")) << "x";
    fs::create_directory_symlink(paths::data("recordings"), paths::data("watch/2000"));
    for (const auto& [watch, file] :
         std::vector<std::pair<std::string, std::string>>{{"1000", "../outside.wav"},
                                                          {"..", "outside.wav"},
                                                          {"", "1.wav"},
                                                          {"2000", "1.wav"},
                                                          {"3000", "1.wav"},
                                                          {"1000", "watch.jsonl"},
                                                          {"1000", ".wav"}}) {
        const json args{{"watch", watch}, {"file", file}, {"seconds", 1}};
        CHECK_EQ(scanner.ask("watch_record", args), "There is no such recording.");
        CHECK(!t.sound.ask(Door::listen, "play", args).ok);
    }
    for (const char* action : {"watch_record", "watch_record_stop", "watch_keep"})
        CHECK_EQ(t.sound
                     .ask(Door::listen, action,
                          {{"watch", "1000"},
                           {"file", "8.wav"},
                           {"seconds", 1},
                           {"time", 0},
                           {"hz", 7'100'000},
                           {"mode", "lsb"}})
                     .error,
                 "That isn't for this program.");
    CHECK(!fs::exists(path("8.wav")));
}

// The power goes in the middle of one. What the card had of it is a whole file the next time.
void power_cut(Table& t) {
    Scanner scanner(t);
    Player receiver(t.loop, "pretend.receiver", 48000, Player::all_of(tone(600, 10, 48000, 0.1f)));
    CHECK_EQ(scanner.record("4.wav", 60), "");
    t.wait(3000);
    t.sound.kill();
    std::ofstream(path("4.wav"), std::ios::app) << std::string(5'000, '\1');  // the lengths are behind
    const double said = seconds("4.wav"), bytes = static_cast<double>(fs::file_size(path("4.wav")));
    t.radio.set({{"speaker", "receiver"}});
    t.sound.start();
    CHECK(seconds("4.wav") > said + 0.1 && seconds("4.wav") * 48'000 < bytes);
    CHECK(seconds("4.wav") > 1.5);
    CHECK(t.sound.ask(Door::listen, "play", {{"watch", "1000"}, {"file", "4.wav"}}).ok);
    CHECK(t.sound.ask(Door::listen, "play_stop").ok);
}
}  // namespace

int main() {
    Table t;
    records(t);
    plays_and_keeps(t);
    refuses(t);
    power_cut(t);
    return checks_failed();
}
