// The sun's figures and the forecast: what is believed, what is kept, and how often it's asked for.
#include "../sky/sky.hpp"

#include <sys/stat.h>

#include <cmath>
#include <fstream>
#include <sstream>

#include "hurt.hpp"
#include "world.hpp"

using namespace ox::online;

namespace {
// In NOAA's own format.
const char* flux = R"([{"flux":156,"time_tag":"2026-12-31T17:00:00"}])";
const char* k = R"([{"time_tag":"2026-12-31T15:00:00","Kp":2.33,"a_running":9,"station_count":8},
                    {"time_tag":"2026-12-31T18:00:00","Kp":4.67,"a_running":30,"station_count":8}])";
const char* flare =
    R"([{"time_tag":"2026-12-31T19:58:00Z","satellite":18,"current_class":"C4.1","current_ratio":0.03,
                         "begin_time":"2026-12-31T19:30:00Z","begin_class":"C1.0","max_time":"2026-12-31T19:41:00Z",
                         "max_class":"M2.1","end_time":"2026-12-31T19:55:00Z","end_class":"C9.0"}])";

std::string cycle(int months, double first = 90) {
    json all = json::array();
    for (int m = 0; m < months; ++m) {
        char tag[40];
        std::snprintf(tag, sizeof tag, "%04d-%02d", 2026 + (6 + m) / 12, (6 + m) % 12 + 1);
        all.push_back({{"time-tag", tag},
                       {"predicted_ssn", first - m},
                       {"high_ssn", 99},
                       {"low_ssn", 50},
                       {"predicted_f10.7", 130}});
    }
    return all.dump();
}

void the_sun() {
    CHECK_EQ(read_flux(flux)->value, 156);
    CHECK_EQ(read_flux(flux)->time, new_years_eve - 3 * 3600);
    CHECK_EQ(read_k(k)->value, 4.67);
    CHECK_EQ(read_k(k)->time, new_years_eve + 3600);  // the three hours from 18:00
    CHECK_EQ(read_flare(flare)->size, "M2.1");
    CHECK_EQ(read_flare(flare)->time, new_years_eve - 19 * 60);
    CHECK_EQ(strength_of("M2.1"), 2.1);
    CHECK_EQ(strength_of("X1.0"), 10);
    for (const char* weak : {"C9.9", "", "X", "M", "M-1", "Mnan", "M1e9e", "Z9"})
        CHECK_EQ(strength_of(weak), 0);

    const Sunspots s = *read_sunspots(cycle(24));
    CHECK_EQ(s.in(2026, 7), 90);
    CHECK_EQ(s.in(2027, 1), 84);
    CHECK_EQ(s.in(2020, 1), 90);  // before and after, the nearest
    CHECK_EQ(s.in(2050, 1), 67);
    CHECK_EQ(built_in_sunspots().in(2026, 12), 80.9);
    CHECK_EQ(built_in_sunspots().in(2030, 12), 8.0);
    CHECK_EQ(built_in_sunspots().number.size(), 55u);

    CHECK(!read_flux(R"([{"flux":-5,"time_tag":"2026-12-31T17:00:00"}])"));
    CHECK(!read_flux(R"([{"flux":"156","time_tag":"2026-12-31T17:00:00"}])"));
    CHECK(!read_k(R"([{"time_tag":"2026-12-31T18:00:00","Kp":12}])"));
    CHECK(!read_k("[]"));
    CHECK(!read_sunspots(cycle(5)));
    CHECK(!read_sunspots(cycle(700, 399)));
    CHECK(!read_sunspots(cycle(24, 5)));  // below nothing at the end
    json gap = json::parse(cycle(24));
    gap.erase(10);
    CHECK(!read_sunspots(gap.dump()));
}

// Whatever the files say, what comes out is something the sun can do.
void hostile_sun() {
    const auto all = [](const std::string& s) {
        if (const auto f = read_flux(s)) CHECK(f->value >= 50 && f->value <= 1000);
        if (const auto f = read_k(s)) CHECK(f->value >= 0 && f->value <= 9);
        if (const auto f = read_flare(s)) CHECK(f->size.size() <= 6 && strength_of(f->size) < 1e6);
        if (const auto f = read_sunspots(s))
            for (const double n : f->number) CHECK(n >= 0 && n <= 400);
    };
    for (const std::string& right : {std::string(flux), std::string(k), std::string(flare), cycle(13)}) {
        hurt(right, all);
        hurt_values(json::parse(right), all);
    }
}

// ---- VOACAP

std::string answer_file() {
    std::ifstream in(ANSWER);
    return {std::istreambuf_iterator<char>(in), {}};
}

// The question that voacap-answer.txt answers, by the real program.
Deck deck() {
    return {
        2026,
        12,
        81,
        20,
        21,
        {{{51.52, -.13}, {60.3, 24.3}, {3.65, 14.15, 28.4}}, {{51.52, -.13}, {-41, 175.6}, {7.1, 14.15}}}};
}

void the_cards() {
    // It repeats at its beginning what it was asked, one column to the right.
    std::istringstream said(answer_file()), asked(cards(deck()));
    std::string theirs, ours;
    while (std::getline(said, theirs) && theirs.find("12345678901234567890") == std::string::npos) {
    }
    std::getline(said, theirs);
    const auto cut = [](std::string s) { return s.erase(s.find_last_not_of(" \r") + 1); };
    while (std::getline(asked, ours)) {
        std::getline(said, theirs);
        CHECK_EQ(cut(theirs), " " + cut(ours));
    }
}

void the_tables() {
    const Signals s = *read_tables(answer_file(), deck());
    CHECK_EQ(s.size(), 2u);
    CHECK(s[0] == (std::vector<std::vector<float>>{{17, 15, -88}, {17, 15, -86}}));
    CHECK(s[1] == (std::vector<std::vector<float>>{{-89, -45}, {-120, -48}}));

    const std::string right = answer_file();
    CHECK(!read_tables(right.substr(0, right.size() / 2), deck()));
    CHECK(!read_tables(right + right, deck()));
    CHECK(!read_tables("", deck()));
    const auto fits = [&](const std::string& text) {
        const auto read = read_tables(text, deck());
        if (!read) return;
        CHECK_EQ(read->size(), 2u);
        for (size_t c = 0; c < 2; ++c) {
            CHECK_EQ((*read)[c].size(), 2u);
            for (const auto& hour : (*read)[c]) CHECK_EQ(hour.size(), deck().circuits[c].mhz.size());
        }
    };
    hurt(right, fits);
}

struct Program {
    explicit Program(const std::string& script) {
        v = {folder.path + "/voacapl", folder.path + "/tables", folder.path + "/work"};
        fs::create_directories(v.tables + "/coeffs");
        std::ofstream(v.tables + "/coeffs/coeff01w.bin") << "x";
        std::ofstream(v.program) << "#!/bin/sh\n" << script;
        chmod(v.program.c_str(), 0700);
    }
    Folder folder;
    Voacap v;
    std::atomic<bool> ending = false;
};

void the_program() {
    Program good(
        "[ \"$1 $3 $4\" = '-s deck.dat deck.out' ] && [ -e \"$2/coeffs/coeff01w.bin\" ] &&\n"
        "grep -q QUIT \"$2/run/deck.dat\" && cp " ANSWER " \"$2/run/deck.out\"\n");
    CHECK(good.v.is_there());
    CHECK(good.v.ask(deck(), good.ending).has_value());
    CHECK(good.v.ask(deck(), good.ending).has_value());  // and again, in the same folder

    Program silent("exit 0\n");
    CHECK(!silent.v.ask(deck(), silent.ending));
    Program broken("echo nonsense > \"$2/run/deck.out\"; exit 0\n");
    CHECK(!broken.v.ask(deck(), broken.ending));
    Program crashing("cp " ANSWER " \"$2/run/deck.out\"; kill -9 $$\n");
    CHECK(!crashing.v.ask(deck(), crashing.ending));
    Program missing("");
    fs::remove(missing.v.program);
    CHECK(!missing.v.is_there());
    CHECK(!missing.v.ask(deck(), missing.ending));

    // The service ends while it calculates.
    Program hanging("exec sleep 30\n");
    std::thread ends([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        hanging.ending = true;
    });
    const auto began = std::chrono::steady_clock::now();
    CHECK(!hanging.v.ask(deck(), hanging.ending));
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(5));
    ends.join();
}

// ---- How often, and what stays

struct Watched {
    explicit Watched(double speed)
        : time(new_years_eve, speed),
          clock(time.clock()),
          card(folder.path + "/card"),
          memory(folder.path + "/memory") {}
    void begin() {
        sky.reset();
        fetcher = std::make_unique<Fetcher>(
            loop, clock, memory,
            Fetcher::Around{Pretend{site.port()}.sites(), site.port(), [this] { return network; }});
        sky = std::make_unique<Sky>(loop, clock, *fetcher, card, Voacap{}, [this] { ++changes; });
    }
    bool until(const std::function<bool()>& fn) { return ox::wait_for(loop, 8000, fn); }
    void all_good() {
        site.answer("/noaa/products/summary/10cm-flux.json", flux);
        site.answer("/noaa/products/noaa-planetary-k-index.json", k);
        site.answer("/noaa/json/goes/primary/xray-flares-latest.json", flare);
        site.answer("/noaa/json/solar-cycle/predicted-solar-cycle.json", cycle(24));
    }
    ox::Loop loop;
    Folder folder;
    FastTime time;
    Clock clock;
    Store card, memory;
    PretendSite site;
    bool network = true;
    int changes = 0;
    std::unique_ptr<Fetcher> fetcher;
    std::unique_ptr<Sky> sky;
};

void once_a_day() {
    Watched w(3600);  // an hour in a second
    w.all_good();
    w.begin();
    CHECK_EQ(w.sky->state(), "getting");
    CHECK_EQ(w.sky->fetched(), 0);
    CHECK_EQ(w.sky->sunspots(), 80.9);  // without ever having been online
    CHECK(w.until([&] { return w.sky->state() == "ok" && w.sky->sunspots() == 85; }));
    CHECK_EQ(w.sky->flux()->value, 156);
    CHECK_EQ(w.sky->k()->value, 4.67);
    CHECK(w.changes >= 4);
    CHECK(w.sky->fetched() > new_years_eve);
    ox::wait_for(w.loop, 2500);  // two and a half hours
    CHECK_EQ(w.site.count("/noaa/products/summary/"), 1);

    w.begin();  // a new start finds it on the card, and doesn't ask again
    CHECK_EQ(w.sky->state(), "ok");
    CHECK_EQ(w.sky->flux()->value, 156);
    w.sky->watched(true);
    CHECK(w.until([&] { return w.site.count("/noaa/products/summary/") == 3; }));  // now once an hour
    CHECK_EQ(w.site.count("/noaa/json/solar-cycle/"), 1);                          // but this hardly changes
    w.sky->watched(false);
    CHECK(!w.sky->flare());  // over for more than an hour
    CHECK(w.until([&] { return !w.sky->k(); }));
    CHECK(w.sky->flux().has_value());
}

void what_was_good_stays() {
    Watched w(3600);
    w.all_good();
    w.begin();
    CHECK(w.until([&] { return w.sky->state() == "ok"; }));
    w.site.answer("/noaa/products/summary/10cm-flux.json", "<html>Down</html>");
    w.sky->watched(true);
    CHECK(w.until([&] { return w.sky->state() == "no_answer"; }));
    CHECK_EQ(w.sky->flux()->value, 156);
    w.begin();
    CHECK_EQ(w.sky->flux()->value, 156);
    w.network = false;
    CHECK_EQ(w.sky->state(), "no_internet");
}

// The first of the files isn't there any more, and the second makes no sense. The others come all the same.
void two_are_wrong() {
    Watched w(3600);
    w.all_good();
    w.site.answer("/noaa/json/solar-cycle/predicted-solar-cycle.json",
                  [](const Asked&) { return Answered{404, "?"}; });
    w.site.answer("/noaa/products/summary/10cm-flux.json", "<html>Down</html>");
    w.begin();
    w.sky->watched(true);
    CHECK(w.until([&] { return w.sky->k() && w.sky->flare(); }));
    CHECK_EQ(w.sky->state(), "no_answer");
    CHECK_EQ(w.sky->sunspots(), 80.9);
    ox::wait_for(w.loop, 3000);
    CHECK_EQ(w.site.count("/noaa/json/solar-cycle/"), 1);  // hardly asked for again
    CHECK(w.site.count("/noaa/products/summary/") >= 3);
    w.site.answer("/noaa/products/summary/10cm-flux.json", flux);
    CHECK(w.until([&] { return w.sky->flux().has_value(); }));
}
}  // namespace

int main() {
    the_sun();
    hostile_sun();
    the_cards();
    the_tables();
    the_program();
    once_a_day();
    what_was_good_stays();
    two_are_wrong();
    return checks_failed();
}
