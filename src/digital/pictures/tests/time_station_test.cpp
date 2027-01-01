// "Set the clock from the radio" from beginning to end, with a pretend radio that has something else on each
// frequency. Whatever happens, it ends with "done" or "failed", as Settings waits for that.
#include <map>

#include "made_time.hpp"
#include "tap.hpp"

using namespace ox;
using namespace ox::digital;

namespace {
constexpr double noon = 1'798'718'400;

// Our clock is so much fast, and these stations are there, by their carrier in kHz.
struct Air {
    Bench b;
    double fast_s = 0;
    std::map<int, std::pair<std::string, double>> stations;  // and how strong

    explicit Air(double utc) : b(utc) {}

    std::string step() { return b.system.look("time_station").value("step", "none"); }
    bool over() { return step() == "done" || step() == "failed"; }

    // So many seconds of sound go by, or fewer when it ends.
    void listen(double s) {
        for (double t = 0; t < s && b.tap->now; ++t) {
            const Open* open = b.digital->open_now();
            Samples sound = noise(1, 0.02f, static_cast<unsigned>(b.time));
            for (const auto& [khz, station] : stations) {
                const int64_t below = khz * 1000 - open->hz;
                if (below != (station.first == "RWM" ? 1000 : 500)) continue;
                sound = sent_time(station.first, b.time - fast_s, 1);
                sound = carrier_in_noise(sound, station.second, static_cast<unsigned>(b.time));
            }
            b.hear(sound);
        }
        b.until([&] { return over(); }, 300);
    }
};

void found() {
    Air a(noon + 11 * 60 + 20);
    a.fast_s = 2.5;
    a.stations = {{10'000, {"WWV", 12}}, {5000, {"BPM", 5}}};
    CHECK(a.b.system.look("time_station").is_null());
    CHECK_EQ(a.b.system.listen("time_station_start"), "");
    CHECK_EQ(a.step(), "listening");
    CHECK_EQ(a.b.display.state("by"), "system");
    CHECK(a.b.until([&] { return a.b.radio.state["hz"] == 4'995'000; }));
    CHECK_EQ(a.b.radio.last("borrow")["no_sending"], true);
    // Five seconds on each, and then back to the clearest.
    bool tried_all = false;
    for (int i = 0; i < 40; ++i) {
        a.listen(5);
        const int64_t hz = a.b.digital->open_now()->hz;
        tried_all |= hz == 14'999'500;
        if (tried_all && hz == 9'999'500) break;
    }
    CHECK(tried_all);
    CHECK_EQ(a.b.digital->open_now()->hz, 9'999'500);
    json now = a.b.system.look("time_station");
    CHECK_EQ(now["hz"], 10'000'000);
    a.listen(260);
    now = a.b.system.look("time_station");
    CHECK_EQ(now["step"], "done");
    CHECK_EQ(now["name"], "WWV");
    if (CHECK(now.contains("ahead_s"))) CHECK(std::abs(now["ahead_s"].get<double>() + 2.5) < 0.012);
    // The radio is given back, and the answer stays until System has it.
    CHECK(a.b.until([&] { return a.b.radio.count("give_back") == 1; }));
    CHECK(a.b.digital->open_now() == nullptr);
    CHECK_EQ(a.b.system.listen("time_station_stop"), "");
    CHECK(a.b.system.look("time_station").is_null());
}

void nobody_there() {
    Air a(noon + 40 * 60);
    CHECK_EQ(a.b.system.listen("time_station_start"), "");
    a.listen(330);
    CHECK_EQ(a.step(), "listening");
    a.listen(200);  // it ends after six minutes of sound
    CHECK_EQ(a.step(), "failed");
    CHECK_EQ(a.b.system.look("time_station").value("words", ""),
             "No time station heard. Try again later, or from another place.");
    // And again, from the beginning.
    CHECK_EQ(a.b.system.listen("time_station_start"), "");
    CHECK_EQ(a.step(), "listening");
    CHECK(a.b.system.look("time_station").value("words", "").empty());
}

// Six minutes is the most, also when the sound begins anew again and again and each ear hears just a part.
void always_anew() {
    Air a(noon + 40 * 60);
    CHECK_EQ(a.b.system.listen("time_station_start"), "");
    for (int i = 0; i < 14 && !a.over(); ++i) {
        a.listen(40);
        const Samples some = noise(0.02, 0.02f, 1);
        if (a.b.tap->now) a.b.tap->now->reader->hear({a.b.time, true, some});
    }
    CHECK_EQ(a.step(), "failed");
}

// It ends too when something else comes in between.
void ended_by_others() {
    const auto is_over = [](Air& a) {
        CHECK(a.b.until([&] { return a.over(); }));
        CHECK_EQ(a.step(), "failed");
        CHECK_EQ(a.b.system.look("time_station").value("words", ""), "Stopped. The clock wasn't changed.");
    };
    Air a(noon + 11 * 60);
    CHECK_EQ(a.b.system.listen("time_station_start"), "");
    a.listen(3);
    CHECK_EQ(a.b.display.listen("open", {{"mode", "sstv"}}), "");  // the person opens a mode
    is_over(a);
    CHECK_EQ(a.b.display.state("mode"), "sstv");
    CHECK_EQ(a.b.system.listen("time_station_start"), "Digital modes has the radio.");
    CHECK_EQ(a.b.display.listen("close"), "");

    CHECK_EQ(a.b.system.listen("time_station_start"), "");
    CHECK_EQ(a.b.system.listen("time_station_stop"), "");
    CHECK(a.b.system.look("time_station").is_null());
    CHECK(a.b.until([&] { return a.b.digital->open_now() == nullptr; }));
    CHECK(a.b.until([&] { return a.b.radio.count("give_back") == 2; }));  // or the next one seems to have it

    for (Person* other : {&a.b.display, &a.b.online, &a.b.mcp})
        for (const char* action : {"time_station_start", "time_station_stop"})
            CHECK_EQ(other->listen(action), "Only the clock in Settings asks for that.");
    CHECK_EQ(a.b.system.listen("time_station_start"), "");
    CHECK(a.b.until([&] { return a.b.radio.state["borrowed"].is_object(); }));
    a.b.radio.set({{"borrowed", nullptr}});  // somebody takes the radio back
    is_over(a);
}

// PipeWire is gone: no sound for 15 seconds.
void no_sound() {
    Air a(noon + 11 * 60);
    CHECK_EQ(a.b.system.listen("time_station_start"), "");
    CHECK(!a.b.until([&] { return a.over(); }, 12'000));
    CHECK(a.b.until([&] { return a.over(); }, 8000));
    CHECK_EQ(a.b.system.look("time_station").value("words", ""), "No sound comes from the radio.");
}
}  // namespace

int main() {
    found();
    nobody_there();
    always_anew();
    ended_by_others();
    no_sound();
    return checks_failed();
}
