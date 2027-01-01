// Whole nights of a Watch in a moment: a pretend radio, a pretend clock, and a real folder on the card.
#include "scanner/night.hpp"

#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <random>

#include "check.hpp"
#include "common/bus.hpp"
#include "common/paths.hpp"

using namespace ox::scanner;
namespace fs = std::filesystem;

namespace {
constexpr int64_t evening = 1'798'750'800;  // 31 December 2026, 21:00 UTC
constexpr double hour = 3600, no_end = 1e9;
constexpr int64_t gigabyte = 1'000'000'000;

// Somebody on air, in seconds from the start of the watch.
struct Call {
    size_t row;
    double from, to, dbm = -90;
};

std::string folder() {
    return ox::paths::data("watch");
}

void clear() {
    fs::remove_all(folder());
}

// The card, the radio and Sound. Recordings are as long as they'd be, but take no room here.
struct World : WatchHands {
    std::vector<Call> calls;
    size_t rows = 4;
    std::function<double(double at)> noise = [](double) { return -115.; };
    double picture_off = -2;  // how far the picture's numbers are from the meter's
    bool has_picture = true;
    std::function<int64_t()> free = [] { return 50 * gigabyte; };
    WatchLimits limits;

    std::unique_ptr<WatchStore> store;
    std::optional<Night> night;
    Ms now = 0;
    int64_t clock_off = 0;
    std::mt19937 dice{62};
    std::normal_distribution<double> hiss{0, 1}, in_picture{0, 1};

    size_t on = 0;
    Ms tuned = 0;
    struct Recording {
        std::string file;
        Ms from;
        double seconds, before;
        Ms to = 0;
    };
    std::vector<Recording> recordings;
    bool running = false;

    Moment moment() const { return {now, evening + now / 1000 + clock_off}; }
    double at() const { return static_cast<double>(now) / 1000; }

    void switch_on() {
        store = std::make_unique<WatchStore>(folder(), [this] { return free(); }, limits);
    }
    void begin() {
        if (!store) switch_on();
        Watch w;
        w.from = moment().utc;
        for (size_t i = 0; i < rows; ++i)
            w.rows.push_back({7'050'000 + static_cast<int64_t>(i) * 10'000, "lsb", ""});
        store->begin(w);
        night.emplace(*store, *this, std::vector<std::string>(rows, "40m voice"), moment());
    }
    // The power goes, in the middle of whatever it does.
    void power_cut() {
        night.reset();
        store.reset();
        if (running) recordings.back().to = now;
        running = false;
    }

    void tune(const WatchRow& row) override {
        on = static_cast<size_t>((row.hz - 7'050'000) / 10'000);
        tuned = now;
    }
    void record(const std::string& file, double seconds, double before) override {
        CHECK(!running);
        recordings.push_back({file, now, seconds, before});
        running = true;
        std::ofstream(path(file)) << "x";
    }
    void record_stop() override {
        if (running) grow();
        running = false;
        recordings.back().to = now;
    }
    std::string path(const std::string& file) { return store->file_path(store->all().front(), file); }
    void grow() {
        const auto& r = recordings.back();
        const double s = std::min(static_cast<double>(now - r.from) / 1000 + r.before, r.seconds);
        fs::resize_file(path(r.file), static_cast<uintmax_t>(44 + s * 48'000));
    }

    double strength() const {
        double dbm = noise(at());
        for (const Call& c : calls)
            if (c.row == on && at() >= c.from && at() < c.to) dbm = std::max(dbm, c.dbm);
        return dbm;
    }
    void go(double until_s) {
        for (; at() < until_s; now += 50) {
            // Four readings a second and a half after it was tuned, as on the radio.
            if (now - tuned >= 250 && now % 100 == 0) {
                const auto seen =
                    has_picture ? std::optional(noise(at()) + picture_off + in_picture(dice)) : std::nullopt;
                night->reading(moment(), strength() + hiss(dice), seen);
            }
            if (now % 100 == 50) night->tick(moment());
            if (running && now % 10'000 == 0) grow();
        }
    }
    void end() {
        night->stop(moment());
        store->end("finished", "", moment().utc);
        night.reset();
    }
    const std::vector<WatchMark>& marks() const { return store->all().front().marks; }
};

double from(const WatchMark& m) {
    return static_cast<double>(m.from - evening);
}

void a_whole_night() {
    clear();
    World w;
    // A call every two or three minutes from nine in the evening to seven, on one of four.
    std::mt19937 dice(7);
    for (double at = 20; at < 10 * hour - 60;) {
        const double lasts = 6 + dice() % 60;
        w.calls.push_back({dice() % 4, at, at + lasts, -100. + dice() % 50});
        at += lasts + 20 + dice() % 200;
    }
    w.begin();
    w.go(10 * hour);
    w.end();

    CHECK(w.calls.size() > 200);
    CHECK_EQ(w.marks().size(), w.calls.size());
    CHECK_EQ(w.recordings.size(), w.calls.size());
    for (size_t i = 0; i < std::min(w.marks().size(), w.calls.size()); ++i) {
        const WatchMark& m = w.marks()[i];
        const Call& c = w.calls[i];
        CHECK_EQ(m.n, static_cast<int>(i) + 1);
        CHECK_EQ(m.row, c.row);
        // It takes turns, so it can be there some seconds late, and never early.
        CHECK(from(m) >= c.from - 1 && from(m) <= c.from + 5);
        CHECK(std::abs(from(m) + m.seconds - c.to) <= 1.5);
        CHECK(std::abs(m.peak_dbm - c.dbm) < 5);
        // The recording goes on for the five seconds in which he could have come back.
        const double recorded = static_cast<double>(w.recordings[i].to - w.recordings[i].from) / 1000;
        CHECK(recorded >= m.seconds + 4.8 && recorded <= m.seconds + 5.5);
        CHECK(fs::exists(w.path(m.file)));
    }
    // It reads the same after the radio was switched off and on.
    const auto before = w.marks();
    w.switch_on();
    CHECK_EQ(w.store->all().front().state, "finished");
    CHECK_EQ(w.marks().size(), before.size());
    for (size_t i = 0; i < before.size(); ++i)
        CHECK(w.marks()[i].from == before[i].from && w.marks()[i].seconds == before[i].seconds);
}

void nobody_all_night() {
    // The noise goes up and down by 20 dB in some hours, and a lamp next door comes on at once.
    for (const bool picture : {true, false}) {
        clear();
        World w;
        w.has_picture = picture;
        w.noise = [picture](double at) {
            return -115 + 10 * std::sin(at / 3000) + (picture && at > 2 * hour && at < 3 * hour ? 18 : 0);
        };
        w.begin();
        w.go(8 * hour);
        w.end();
        CHECK(w.marks().empty() && w.recordings.empty());
    }
    // On one frequency alone, where nothing begins anew: that lamp, on and off all night.
    clear();
    World lamp;
    lamp.rows = 1;
    lamp.noise = [](double at) { return std::fmod(at, 600) < 300 ? -115. : -97.; };
    lamp.begin();
    lamp.go(8 * hour);
    lamp.end();
    CHECK(lamp.marks().empty());
    // One crackle is no station either.
    clear();
    World w;
    w.rows = 1;
    for (int i = 1; i < 50; ++i) w.calls.push_back({0, i * 60., i * 60. + 0.1, -60});
    w.begin();
    w.go(hour);
    w.end();
    CHECK(w.marks().empty());
}

void always_there() {
    clear();
    World w;
    w.calls = {{1, 0, no_end}, {2, 1000, 1020}, {3, 4000, 4030}, {0, 9000, 9060}};
    w.begin();
    w.go(3 * hour);
    w.end();
    CHECK_EQ(w.marks().size(), 4u);
    const WatchMark& m = w.marks()[0];
    CHECK_EQ(m.row, 1u);
    CHECK(from(m) <= 5);
    CHECK(m.seconds > 3 * hour - 90);  // marked all along
    CHECK(std::abs(static_cast<double>(w.recordings[0].to - w.recordings[0].from) / 1000 - 60) < 1);
    CHECK_EQ(w.recordings.size(), 4u);  // once, and never again
    // Nobody had to wait for him.
    for (size_t i = 1; i < 4; ++i) CHECK(std::abs(from(w.marks()[i]) - w.calls[i].from) <= 6);

    // He stops for an hour and comes back: marked again, and not recorded again.
    clear();
    World again;
    again.calls = {{1, 0, hour}, {1, 2 * hour, no_end}};
    again.begin();
    again.go(3 * hour);
    again.end();
    CHECK_EQ(again.marks().size(), 2u);
    CHECK(std::abs(again.marks()[0].seconds - hour) < 70);
    CHECK(again.marks()[1].file.empty());
    CHECK(std::abs(from(again.marks()[1]) - 2 * hour) < 70);
    CHECK_EQ(again.recordings.size(), 1u);
}

void a_long_talk() {
    clear();
    World w;
    w.calls = {{0, 300, 300 + 1800}, {2, 1200, 1230}};
    w.begin();
    w.go(hour);
    w.end();
    CHECK_EQ(w.marks().size(), 2u);
    // Ten minutes of it, and marked for as long as it was there.
    CHECK(std::abs(static_cast<double>(w.recordings[0].to - w.recordings[0].from) / 1000 - 600) < 1);
    CHECK(std::abs(w.marks()[0].seconds - 1800) < 65);
    CHECK(std::abs(from(w.marks()[1]) - 1200) < 6);  // found while the first went on
}

void one_frequency_alone() {
    clear();
    World w;
    w.rows = 1;
    w.calls = {{0, 100, 100.6}, {0, 200, 260}, {0, 1000, 1000 + 1500}, {0, 5000, 5010}};
    w.begin();
    w.go(2 * hour);
    w.end();
    CHECK_EQ(w.marks().size(), 4u);
    for (size_t i = 0; i < std::min<size_t>(w.marks().size(), 4); ++i)
        CHECK(from(w.marks()[i]) - w.calls[i].from <= 1);  // nothing is missed
    for (const auto& r : w.recordings) CHECK_EQ(r.before, 5);
    CHECK(std::abs(w.marks()[2].seconds - 1500) < 2);
    CHECK_EQ(w.recordings.size(), 4u);
    CHECK_EQ(w.recordings[2].seconds, 600);

    // On air from the first moment on, and alone: nothing to wait for, so it's an ordinary long one.
    clear();
    World there;
    there.rows = 1;
    there.calls = {{0, 0, hour}};
    there.begin();
    there.go(1.5 * hour);
    there.end();
    CHECK_EQ(there.marks().size(), 1u);
    CHECK(std::abs(there.marks()[0].seconds - hour) < 3);
}

void twenty_of_them() {
    clear();
    World w;
    w.rows = 20;
    for (size_t i = 0; i < 20; ++i)
        w.calls.push_back({i, 200. + 100. * static_cast<double>(i), 240. + 100. * static_cast<double>(i)});
    w.begin();
    w.go(hour);
    w.end();
    CHECK_EQ(w.marks().size(), 20u);
    for (const WatchMark& m : w.marks()) CHECK(from(m) - w.calls[m.row].from <= 21);
}

// A noisy band, where a reading now and then is 7 dB over the quiet one, and the picture isn't steady either.
// That doesn't keep him on air.
void he_has_gone() {
    for (const size_t rows : {1, 4}) {
        clear();
        World w;
        w.rows = rows;
        w.hiss = std::normal_distribution<double>(0, 2.5);
        w.in_picture = std::normal_distribution<double>(0, 1.3);
        for (size_t i = 0; i < 20; ++i) {
            const double at = 200 + static_cast<double>(i) * 300;
            w.calls.push_back({i % rows, at, at + 40, -85});
        }
        w.begin();
        w.go(2 * hour);
        w.end();
        double marked = 0;
        for (const WatchMark& m : w.marks()) marked += m.seconds;
        CHECK_EQ(w.marks().size(), 20u);
        CHECK(marked > 20 * 35 && marked < 20 * 45);
    }
}

void the_meter_and_the_picture_disagree() {
    for (const double off : {-8., 6., 12.}) {
        clear();
        World w;
        w.picture_off = off;
        w.calls = {{1, 500, 530, -95}, {3, 900, 930, -95}};
        w.begin();
        w.go(hour);
        w.end();
        CHECK_EQ(w.marks().size(), 2u);
    }
}

// ---- The card

void two_gigabytes_each() {
    clear();
    World w;
    w.rows = 2;
    // Somebody is always on air on one of two, ten minutes long: 29 MB each, 14 hours to fill it.
    for (int i = 0; i < 200; ++i)
        w.calls.push_back({static_cast<size_t>(i % 2), i * 620. + 10, i * 620. + 600});
    w.begin();
    w.go(24 * hour);
    w.end();
    int64_t bytes = 0;
    for (const auto& r : w.recordings) bytes += static_cast<int64_t>(fs::file_size(w.path(r.file)));
    CHECK(bytes > 1'900'000'000 && bytes <= 2'001'000'000);
    CHECK(w.marks().size() > 130);  // it went on marking
    CHECK(w.marks().back().file.empty());
}

void the_oldest_goes_first() {
    clear();
    World w;
    w.rows = 1;
    w.limits.all = 100'000'000;  // the same with less
    for (int i = 0; i < 40; ++i) w.calls.push_back({0, i * 700. + 10, i * 700. + 610});
    std::vector<std::string> ids;
    for (int i = 0; i < 3; ++i) {
        w.begin();
        ids.push_back(w.store->running()->id);
        w.go(w.at() + 1000);  // two recordings of 30 MB or so
        w.end();
        int64_t bytes = 0;
        for (const auto& f : fs::recursive_directory_iterator(folder()))
            if (f.is_regular_file()) bytes += static_cast<int64_t>(f.file_size());
        CHECK(bytes <= 100'000'000 + 30'000'000);  // what one recording can add before it looks again
    }
    CHECK(!w.store->find(ids[0]));
    CHECK(!fs::exists(folder() + "/" + ids[0]));
    CHECK(w.store->find(ids[2]));
}

void ten_watches() {
    clear();
    World w;
    w.rows = 1;
    for (int i = 0; i < 13; ++i) {
        w.begin();
        w.go(w.at() + 2);
        w.end();
    }
    CHECK_EQ(w.store->all().size(), 10u);
    CHECK_EQ(std::distance(fs::directory_iterator(folder()), {}), 10);
    CHECK(w.store->all().front().from > w.store->all().back().from);
    // Two that began in the same second are two.
    w.begin();
    w.end();
    w.begin();
    w.end();
    CHECK(w.store->all()[0].id != w.store->all()[1].id);
}

void little_room_left() {
    clear();
    World w;
    w.rows = 2;
    // Something else fills the card after an hour, in the middle of a recording, and somebody clears it
    // later.
    w.free = [&w] { return w.at() > hour && w.at() < 2 * hour ? gigabyte - 1 : 5 * gigabyte; };
    w.calls = {{0, 600, 660},
               {1, hour - 60, hour + 60},
               {0, hour + 600, hour + 660},
               {1, 2 * hour + 60, 2 * hour + 90}};
    w.begin();
    w.go(3 * hour);
    w.end();
    CHECK_EQ(w.marks().size(), 4u);
    CHECK_EQ(w.recordings.size(), 3u);
    CHECK(w.recordings[1].to / 1000. < hour + 11);
    CHECK(w.marks()[1].seconds > 110);  // marked to its end
    CHECK(w.marks()[2].file.empty());
    CHECK(!w.marks()[3].file.empty());
}

void a_card_that_cant_be_written() {
    clear();
    World w;
    w.rows = 1;
    w.calls = {{0, 60, 90}};
    w.begin();
    const std::string notes = folder() + "/" + w.store->running()->id + "/watch.jsonl";
    fs::remove(notes);
    fs::create_symlink("/dev/full", notes);  // no byte more
    w.go(200);
    CHECK_EQ(w.marks().size(), 1u);  // as long as it runs, it still knows
    w.end();

    // No folder for it at all: it says so, and nothing runs.
    fs::remove_all(folder());
    std::ofstream(folder()) << "not a folder";
    World none;
    std::string said;
    try {
        none.begin();
    } catch (const ox::Refused& e) {
        said = e.what();
    }
    CHECK_EQ(said, "The card can't be written.");
    CHECK(!none.store->running());
    fs::remove(folder());
}

// ---- The power

void power_cuts_through_the_night() {
    clear();
    World w;
    for (int i = 0; i < 60; ++i)
        w.calls.push_back({static_cast<size_t>(i % 4), i * 300. + 20, i * 300. + 80});
    size_t marks = 0;
    for (int part = 0; part < 9; ++part) {
        w.begin();
        // Each goes in the middle of a recording.
        const double cut = part * 1800 + 1550;
        w.go(cut);
        const auto before = w.marks();
        CHECK(w.running);
        w.power_cut();
        w.switch_on();
        const Watch& now = w.store->all().front();
        CHECK_EQ(now.state, "stopped");
        CHECK_EQ(now.why, "Stopped: the radio was switched off");
        CHECK(!w.store->running());  // it doesn't start again by itself
        CHECK_EQ(now.marks.size(), before.size());
        // All but the one under way are as they were, with their recordings.
        for (size_t i = 0; i + 1 < before.size(); ++i) {
            CHECK_EQ(now.marks[i].seconds, before[i].seconds);
            CHECK(fs::exists(w.path(now.marks[i].file)));
        }
        // And of that one, what Sound had on the card.
        CHECK(now.marks.back().seconds > 0);
        CHECK(now.ended > now.from && now.ended <= w.moment().utc);
        marks += now.marks.size();
        w.now += 300'000 - w.now % 300'000;
    }
    CHECK(marks > 45);
}

// Somebody who comes and goes the whole night. Nobody reads so many, and the file ends somewhere too.
void more_than_anybody_reads() {
    clear();
    World w;
    w.rows = 1;
    w.limits.marks = 100;
    for (int i = 0; i < 110; ++i) w.calls.push_back({0, 20 + i * 9., 23 + i * 9.});
    w.begin();
    w.go(110 * 9 + 60);
    w.end();
    CHECK_EQ(w.marks().size(), 100u);
    CHECK_EQ(w.recordings.size(), 100u);
    CHECK_EQ(w.marks()[99].file, "100.wav");
}

// Nothing but the notes says then how long he was there.
void a_power_cut_without_a_recording() {
    clear();
    World w;
    w.free = [] { return gigabyte / 100; };
    w.calls = {{1, 300, 900}};
    w.begin();
    w.go(800);
    CHECK(!w.running);
    w.power_cut();
    w.switch_on();
    const auto& marks = w.store->all().front().marks;
    if (CHECK_EQ(marks.size(), 1u)) CHECK(marks[0].seconds > 430 && marks[0].seconds < 500);
}

void cut_at_every_byte() {
    clear();
    World w;
    w.rows = 2;
    w.calls = {{0, 20, 30}, {1, 50, 130}, {0, 200, 210}};
    w.begin();
    w.go(300);
    w.end();
    const std::string id = w.store->all()[0].id, notes = folder() + "/" + id + "/watch.jsonl";
    std::ifstream in(notes);
    const std::string all((std::istreambuf_iterator<char>(in)), {});
    CHECK(all.size() > 500);
    size_t most = 0;
    for (size_t n = 0; n <= all.size(); ++n) {
        // What the card had of it, and then sometimes zeros, as some cards leave them.
        std::ofstream(notes) << all.substr(0, n) << std::string(n % 3 == 0 ? 5 : 0, '\0');
        WatchStore store(folder(), [] { return gigabyte; });
        if (n < all.find('\n') + 1) {
            CHECK(store.all().empty());
            continue;
        }
        const Watch& now = store.all().at(0);
        const size_t lines =
            static_cast<size_t>(std::count(all.begin(), all.begin() + static_cast<long>(n), '\n'));
        CHECK(now.marks.size() >= most && now.marks.size() <= 3);
        most = std::max(most, now.marks.size());
        CHECK_EQ(now.state, n == all.size() ? "finished" : "stopped");
        CHECK(lines < 2 || !now.marks.empty());
        // A line that comes after it is whole again.
        store.saved(id, 1);
        WatchStore later(folder(), [] { return gigabyte; });
        if (!now.marks.empty()) CHECK(later.all().at(0).marks[0].saved);
    }
    CHECK_EQ(most, 3u);
}

void strange_files() {
    clear();
    fs::create_directories(folder() + "/1000");  // it was being deleted when the power went
    std::ofstream(folder() + "/1000/1.wav") << std::string(1000, 'x');
    fs::create_directories(folder() + "/buzz");  // not a watch
    fs::create_directories(folder() + "/2000");
    std::ofstream(folder() + "/2000/watch.jsonl") << "[1]\n{\"rows\": 5}\n\n{}\nnonsense\n";
    fs::create_directories(folder() + "/3000");
    std::ofstream(folder() + "/3000/watch.jsonl")
        << R"({"from": 3000, "until": 0, "by_mcp": false, "rows": [{"hz": 7100000, "mode": "lsb", "name": "a"}]})"
        << "\n"
        << R"({"mark": {"n": 1, "row": 7, "from": 3001, "seconds": 5, "peak_dbm": -90, "file": ""}})" << "\n"
        << R"({"mark": {"n": 3, "row": 0, "from": "3001", "seconds": 5, "peak_dbm": -90, "file": ""}})"
        << "\n"
        << R"({"here": "late", "state": 7})" << "\n"
        << R"({"mark": {"n": 2, "row": 0, "from": 3001, "seconds": 5, "peak_dbm": -90, "file": "2.wav"}})"
        << "\n";
    WatchStore store(folder(), [] { return gigabyte; });
    CHECK(!fs::exists(folder() + "/1000"));
    CHECK(fs::exists(folder() + "/buzz"));
    if (!CHECK_EQ(store.all().size(), 1u)) return;
    CHECK_EQ(store.all()[0].marks.size(), 1u);    // a damaged line costs that line
    CHECK(store.all()[0].marks[0].file.empty());  // its recording isn't there
    // No name from outside leads anywhere else.
    for (const char* id : {"..", "../settings", "", "9999"}) {
        store.remove(id);
        store.remove(id, 1);
        store.saved(id, 1);
        CHECK(!store.find(id));
    }
    CHECK(fs::exists(folder()));
    store.remove("3000");
    CHECK(store.all().empty() && !fs::exists(folder() + "/3000"));
}

void one_recording_less() {
    clear();
    World w;
    w.rows = 1;
    w.calls = {{0, 20, 30}, {0, 50, 60}};
    w.begin();
    w.go(100);
    w.end();
    const std::string id = w.store->all()[0].id, file = w.path(w.marks()[0].file);
    w.store->remove(id, 1);
    w.store->saved(id, 2);
    CHECK(!fs::exists(file));
    w.switch_on();
    CHECK_EQ(w.marks().size(), 1u);
    CHECK_EQ(w.marks()[0].n, 2);
    CHECK(w.marks()[0].saved);
}

// ---- The radio and the clock

void the_radio_goes_and_comes_back() {
    clear();
    World w;
    w.calls = {{1, 300, 400}, {2, 1000, 1030}};
    w.begin();
    w.go(350);
    w.night->pause(w.moment());
    CHECK(!w.running);
    CHECK_EQ(w.marks().size(), 1u);
    CHECK(std::abs(w.marks()[0].seconds - 50) < 6);
    w.night->reading(w.moment(), -50, -115);  // from before, and too late
    w.now += 200'000;
    w.night->tick(w.moment());
    w.night->go_on(w.moment());
    w.go(1200);
    w.end();
    CHECK_EQ(w.marks().size(), 2u);
    CHECK(std::abs(from(w.marks()[1]) - 1000) < 6);
}

void somebody_sets_the_clock() {
    clear();
    World w;
    w.calls = {{1, 300, 400}, {2, 1000, 1030}};
    w.begin();
    w.go(350);
    w.clock_off = -3600;
    w.go(1100);
    w.end();
    CHECK_EQ(w.marks().size(), 2u);
    CHECK(std::abs(w.marks()[0].seconds - 99) < 6);
    CHECK(std::abs(from(w.marks()[1]) - (1000 - 3600)) < 6);
}

void sound_says_no() {
    clear();
    World w;
    w.calls = {{1, 300, 330}};
    w.begin();
    w.go(310);
    CHECK(w.night->recording());
    w.night->not_recorded(w.moment());
    CHECK(!w.night->recording());
    w.go(400);
    w.end();
    CHECK_EQ(w.marks().size(), 1u);
    CHECK(w.marks()[0].file.empty());
    CHECK(w.marks()[0].seconds > 25);
}
}  // namespace

int main() {
    a_whole_night();
    nobody_all_night();
    always_there();
    a_long_talk();
    one_frequency_alone();
    twenty_of_them();
    he_has_gone();
    the_meter_and_the_picture_disagree();
    two_gigabytes_each();
    the_oldest_goes_first();
    ten_watches();
    little_room_left();
    a_card_that_cant_be_written();
    power_cuts_through_the_night();
    a_power_cut_without_a_recording();
    more_than_anybody_reads();
    cut_at_every_byte();
    strange_files();
    one_recording_less();
    the_radio_goes_and_comes_back();
    somebody_sets_the_clock();
    sound_says_no();
    return checks_failed();
}
