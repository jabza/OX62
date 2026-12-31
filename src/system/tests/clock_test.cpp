// The clock, who may set it, and the GPS that says where and when we are.
#include "../clock.hpp"

#include <fcntl.h>
#include <pty.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

#include "../files.hpp"
#include "../gps.hpp"
#include "../places.hpp"
#include "check.hpp"
#include "fake_others.hpp"
#include "radio.hpp"

using namespace ox;
using namespace ox::system;

namespace {
struct World {
    Loop loop;
    Bus theirs{loop}, ours{loop};
    FakeRadio radio;
    FakeSystemd systemd{theirs};
    Settings settings{ours};
    Kept kept;
    Units units{ours};
    Screen screen{ours};
    std::vector<double> set;
    Clock clock;

    explicit World(const json& start = {{"clock.auto", true}, {"clock.zone", "UTC"}})
        : radio(theirs, start),
          clock(ours, settings, kept, units, screen, [] {}, [this](double t) { set.push_back(t); }) {
        CHECK(until(loop, [&] { return !systemd.log.empty(); }));
        systemd.log.clear();
    }
    std::string by() const {
        const json b = clock.status()["set_by"];
        return b.is_null() ? "nobody" : b.get<std::string>();
    }
    std::string by_hand(const json& args) {
        try {
            clock.by_hand(args);
        } catch (const Refused& e) {
            return e.what();
        }
        return "";
    }
};

void internet_says(double when) {
    const std::string file = place("/run/systemd/timesync/synchronized");
    std::filesystem::create_directories(std::filesystem::path(file).parent_path());
    std::ofstream(file) << "";
    const timeval times[2] = {{time_t(when), 0}, {time_t(when), 0}};
    CHECK(utimes(file.c_str(), times) == 0);
}

void by_hand() {
    World w;
    CHECK_EQ(w.by(), "nobody");
    CHECK_EQ(w.by_hand({{"date", "2026-12-31"}}), "");
    CHECK_EQ(w.by(), "hand");
    CHECK(w.set.size() == 1 && std::floor(w.set[0] / 86400) == 20818);  // the 31st of December 2026

    w.radio.set({{"clock.zone", "Asia/Kolkata"}});
    CHECK(until(w.loop, [&] { return w.clock.status()["offset_s"] == 19800; }));
    CHECK_EQ(w.by_hand({{"time", "14:05"}}), "");
    CHECK_EQ(int64_t(w.set.back()) % 86400, 8 * 3600 + 35 * 60);  // 14:05 there

    for (const char* bad : {"2026-02-31", "2026-13-01", "2025-12-31", "2026-12", "", "31/12/2026",
                            "2026-12-31-1", "2026-1x-01"})
        CHECK_EQ(w.by_hand({{"date", bad}}), "That isn't a date.");
    for (const char* bad : {"24:00", "12:60", "12", "", "noon", "-1:00"})
        CHECK_EQ(w.by_hand({{"time", bad}}), "That isn't a time.");
    CHECK_EQ(w.set.size(), 2u);
}

void who_comes_first() {
    World w;
    const double now = clock_now();
    w.clock.from_phone((now + 100) * 1000, 200);
    CHECK_EQ(w.by(), "phone");
    CHECK(w.set.size() == 1 && std::abs(w.set[0] - (now + 100.1)) < 0.05);
    // Nearly right already: nothing to jump for.
    w.clock.from_phone(clock_now() * 1000 - 50, 100);
    CHECK_EQ(w.set.size(), 1u);
    // Too slow a connection, or a phone that doesn't know either.
    w.clock.from_phone((now + 500) * 1000, 3000);
    w.clock.from_phone(0, 10);
    CHECK_EQ(w.set.size(), 1u);

    w.clock.from_gps(-2);
    CHECK_EQ(w.by(), "gps");
    CHECK(w.set.size() == 2 && std::abs(w.set[1] - clock_now() + 2) < 0.1);
    w.clock.from_phone((now + 100) * 1000, 20);
    CHECK_EQ(w.by(), "gps");

    internet_says(now);
    CHECK(until(w.loop, [&] { return w.by() == "internet"; }, Millis(6000)));
    CHECK_EQ(w.clock.status()["set_at"].get<int64_t>(), int64_t(now));
    w.clock.from_gps(-2);
    w.clock.from_phone((now + 100) * 1000, 20);
    CHECK_EQ(w.by(), "internet");
    CHECK_EQ(w.set.size(), 2u);

    w.radio.set({{"clock.auto", false}});
    CHECK(until(w.loop, [&] { return w.systemd.log.size() == 1; }));
    CHECK_EQ(w.systemd.log.back(), "stop systemd-timesyncd.service");
    CHECK_EQ(w.by_hand({{"time", "12:00"}}), "");
    w.clock.from_gps(-2);
    w.clock.from_phone((now + 100) * 1000, 20);
    CHECK_EQ(w.by(), "hand");
    CHECK_EQ(w.set.size(), 3u);
}

void own_time_server() {
    World w;
    const std::string file = place("/run/systemd/timesyncd.conf.d/ox62-server.conf");
    w.radio.set({{"clock.server", "time.example.org"}});
    CHECK(until(w.loop, [&] { return !w.systemd.log.empty(); }));
    CHECK_EQ(w.systemd.log.back(), "restart systemd-timesyncd.service");
    CHECK_EQ(read_file(file), "[Time]\nNTP=time.example.org\n");
    w.radio.set({{"clock.server", ""}});
    CHECK(until(w.loop, [&] { return w.systemd.log.size() == 2; }));
    CHECK(!std::filesystem::exists(file));
}

void zones() {
    World w({{"clock.auto", true}, {"clock.zone", "auto"}});
    CHECK_EQ(w.clock.status()["zone"].get<std::string>(), "UTC");
    w.clock.set_zone_here("Asia/Tokyo");
    CHECK_EQ(w.clock.status()["offset_s"].get<int>(), 9 * 3600);
    w.clock.set_zone_here("../../../etc/passwd");
    w.clock.set_zone_here("Nowhere/Town");
    CHECK_EQ(w.clock.status()["zone"].get<std::string>(), "Asia/Tokyo");
    // Remembered, for before Stations has started the next time.
    CHECK_EQ(Kept().get("zone").get<std::string>(), "Asia/Tokyo");
    w.radio.set({{"clock.zone", "America/New_York"}});
    CHECK(until(w.loop, [&] { return w.clock.status()["zone"] == "America/New_York"; }));

    const json all = time_zones(), lands = countries();
    CHECK(all.size() > 300 && lands.size() > 200);
    CHECK(std::ranges::find(all, json{{"value", "Europe/London"}, {"label", "London, United Kingdom"}}) !=
          all.end());
    for (const auto& z : all) CHECK(is_time_zone(z["value"]));
    for (const char* bad : {"", "/etc/passwd", "Europe", "Europe/../../../../etc/passwd"})
        CHECK(!is_time_zone(bad));
}

void from_a_time_station() {
    World w;
    json state = nullptr;
    int asked = 0;
    w.radio.digital.look("time_station", [&](const json&, const Caller&) { return state; });
    w.radio.digital.listen("time_station_start",
                           [&](const json&, const Caller&) { return ++asked, nullptr; });
    w.radio.digital.start();
    wait(w.loop, Millis(50));
    const auto says = [&](json s) {
        state = std::move(s);
        w.radio.digital.changed("time_station", state);
        wait(w.loop, Millis(50));
    };
    w.clock.from_radio();
    says({{"step", "listening"}, {"hz", 9996000}});
    CHECK_EQ(asked, 1);
    CHECK_EQ(w.clock.status()["job"]["step"].get<std::string>(), "listening");
    says({{"step", "done"}, {"name", "RWM"}, {"ahead_s", 1.23}});
    CHECK(w.radio.told("Clock set from RWM. It was 1.2 s slow."));
    CHECK(w.set.size() == 1 && std::abs(w.set[0] - clock_now() - 1.23) < 0.3);
    CHECK_EQ(w.by(), "radio");
    says({{"step", "done"}, {"name", "RWM"}, {"ahead_s", 1.23}});  // said again, but nobody asked
    CHECK_EQ(w.set.size(), 1u);
    w.clock.from_radio();
    says({{"step", "done"}, {"name", "RWM"}, {"ahead_s", -0.01}});
    CHECK(w.radio.told("The clock was already right."));
    w.clock.from_radio();
    says({{"step", "failed"}});
    CHECK(w.radio.told("No time station heard. Try again later, or from another place."));
    CHECK_EQ(w.set.size(), 1u);
}

// However it ends, the job ends too. Otherwise the page about the clock says "starting" until the next
// restart.
void a_time_station_that_ends_early() {
    World w;
    const auto job = [&] { return w.clock.status()["job"]; };
    const auto words = [&] {
        const json result = w.clock.status()["result"];
        return result.is_null() ? "" : result["words"].get<std::string>();
    };
    w.clock.from_radio();  // Digital modes isn't there at all
    CHECK(until(w.loop, [&] { return job().is_null(); }));
    CHECK_EQ(words(), "That part of the radio isn't answering");

    auto bus = std::make_unique<Bus>(w.loop);
    auto digital = std::make_unique<Service>(*bus, "Digital");
    json state = nullptr;
    std::string refuses;
    digital->look("time_station", [&](const json&, const Caller&) { return state; });
    digital->listen("time_station_start", [&](const json&, const Caller&) {
        if (!refuses.empty()) throw Refused(refuses);
        return nullptr;
    });
    digital->listen("time_station_stop", [&](const json&, const Caller&) { return nullptr; });
    digital->start();
    wait(w.loop, Millis(50));
    const auto says = [&](json s) {
        state = std::move(s);
        digital->changed("time_station", state);
        wait(w.loop, Millis(50));
    };

    refuses = "Stop sending first.";
    w.clock.from_radio();
    CHECK(until(w.loop, [&] { return job().is_null(); }));
    CHECK_EQ(words(), "Stop sending first.");
    CHECK(until(w.loop, [&] { return w.radio.told("Stop sending first."); }));

    refuses = "";
    w.clock.from_radio();
    says(nullptr);  // said before it began
    CHECK_EQ(job()["step"], "starting");
    says({{"step", "listening"}, {"hz", 9996000}});
    w.clock.stop_radio();
    says(nullptr);
    CHECK(job().is_null());
    CHECK_EQ(words(), "");  // whoever stops it knows

    w.clock.from_radio();
    says({{"step", "listening"}, {"hz", 9996000}});
    digital.reset();  // it crashed
    bus.reset();
    CHECK(until(w.loop, [&] { return job().is_null(); }));
    CHECK_EQ(words(), "No time station heard. Try again later, or from another place.");
    CHECK_EQ(w.set.size(), 0u);
}

// ---- GPS

std::string sentence(const std::string& inside) {
    unsigned sum = 0;
    for (const char c : inside) sum ^= static_cast<unsigned char>(c);
    char end[8];
    std::snprintf(end, sizeof end, "*%02X\r\n", sum);
    return "$" + inside + end;
}

void reading_nmea() {
    Nmea n;
    // How a u-blox 7 in a USB stick says it. This one is at the Royal Observatory in Greenwich.
    const std::string rmc = sentence("GPRMC,120000.00,A,5128.6780,N,00000.0880,W,0.012,,311226,,,A");
    CHECK(!n.take(rmc.substr(0, 20)));  // in two pieces, as it may come
    CHECK(n.take(rmc.substr(20)));
    CHECK(n.fix().at && std::abs(n.fix().at->lat - 51.47797) < 1e-4 &&
          std::abs(n.fix().at->lon + 0.00147) < 1e-4);
    CHECK_EQ(n.new_time().value_or(0), 1798718400.0);
    CHECK(!n.new_time());
    CHECK(n.take(sentence("GNGGA,120001.00,5128.6780,N,00000.0880,W,1,09,0.92,47.0,M,45.4,M,,")));
    CHECK_EQ(n.fix().satellites, 9);
    CHECK(n.take(sentence("GNRMC,120001.50,A,3351.0000,S,15112.0000,E,0.0,,311226,,,A")));
    CHECK(n.fix().at->lat < -33 && n.fix().at->lon > 151);
    CHECK_EQ(n.new_time().value_or(0), 1798718401.5);

    // Lost again.
    CHECK(n.take(sentence("GPRMC,120002.00,V,,,,,,,311226,,,N")));
    CHECK(!n.fix().at && !n.new_time());

    // The example in the NMEA standard, with the checksum printed there. It is from 1994, so its date isn't
    // believed.
    CHECK(n.take("$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A\r\n"));
    CHECK(n.fix().at && std::abs(n.fix().at->lat - 48.1173) < 1e-4 && !n.new_time());

    // A wrong checksum, noise, and places that don't exist.
    CHECK(!n.take("$GPRMC,120000.00,A,5128.6780,N,00000.0880,W,0.012,,311226,,,A*00\r\n"));
    CHECK(!n.take("$GPRMC,120000.00,A\r\n$*\r\n*$\r\n$GP*zz\r\n\r\n" + std::string(100'000, '$') + "\r\n"));
    CHECK(!n.take("x" + std::string(1, '\0') + "\r\n"));
    CHECK(n.take(sentence("GPRMC,120000.00,A,9928.6780,N,00000.0880,W,0.012,,311226,,,A")));
    CHECK(!n.fix().at);
}

struct PretendGps {
    explicit PretendGps(const std::string& name) : path(place("/dev/" + name)) {
        std::filesystem::create_directories(place("/dev"));
        char slave[100];
        CHECK(openpty(&fd, &other, slave, nullptr, nullptr) == 0);
        fcntl(fd, F_SETFL, O_NONBLOCK);
        std::filesystem::create_symlink(slave, path);
    }
    ~PretendGps() { unplug(); }
    void unplug() {
        if (fd < 0) return;
        std::error_code e;
        std::filesystem::remove(path, e);
        close(fd);
        close(other);
        fd = -1;
    }
    // Whether anyone listens or not.
    void say(const std::string& text) { (void)!write(fd, text.data(), text.size()); }
    std::string path;
    int fd = -1, other = -1;
};

std::string rmc_now(double ahead, const char* place = "5128.6780,N,00000.0880,W") {
    const double t = clock_now() + ahead;
    const time_t whole = time_t(t);
    tm u{};
    gmtime_r(&whole, &u);
    char text[160];
    std::snprintf(text, sizeof text, "GPRMC,%02d%02d%05.2f,A,%s,0.0,,%02d%02d%02d,,,A", u.tm_hour, u.tm_min,
                  u.tm_sec + std::floor((t - double(whole)) * 100) / 100, place, u.tm_mday, u.tm_mon + 1,
                  u.tm_year % 100);
    return sentence(text);
}

void a_receiver() {
    World w({{"clock.auto", true}, {"gps.on", true}, {"gps.grid", true}, {"me.grid", ""}});
    std::vector<double> times;
    Gps gps(w.loop, w.settings, {[] {}, [&](double ahead) { times.push_back(ahead); }});
    CHECK_EQ(gps.status()["state"].get<std::string>(), "none");
    PretendGps other("ttyACM0"), stick("ttyUSB0");  // the first isn't a GPS at all, and says nothing
    int n = 0;
    CHECK(until(
        w.loop,
        [&] {
            // One in five is on time, the others were held up. None comes before its time.
            stick.say(rmc_now(++n % 5 == 0 ? 3.0 : 2.7));
            stick.say(sentence("GPGGA,120001.00,5128.6780,N,00000.0880,W,1,07,0.92,47.0,M,45.4,M,,"));
            wait(w.loop, Millis(20));
            return times.size() == 1;
        },
        Millis(15'000)));
    CHECK(times.size() == 1 && std::abs(times[0] - 3.0) < 0.1);
    const json now = gps.status();
    CHECK_EQ(now["state"].get<std::string>(), "found");
    CHECK_EQ(now["satellites"].get<int>(), 7);
    CHECK_EQ(now["lat"].get<double>(), 51.478);  // no more exact than it has to be
    const std::string grid = now["grid"];
    CHECK_EQ(grid.substr(0, 4), "IO91");
    for (int i = 0; i < 6; ++i) stick.say(rmc_now(3)), wait(w.loop, Millis(20));
    CHECK_EQ(w.radio.settings["me.grid"].get<std::string>(), grid);
    // One wild line doesn't move you.
    stick.say(rmc_now(3, "0100.0000,N,00100.0000,E"));
    wait(w.loop, Millis(50));
    CHECK_EQ(w.radio.settings["me.grid"].get<std::string>(), grid);

    stick.unplug();
    CHECK(until(w.loop, [&] { return gps.status()["state"] == "none"; }));
    w.radio.set({{"gps.on", false}});
    CHECK(until(w.loop, [&] { return gps.status()["state"] == "off"; }));
}
}  // namespace

int main() {
    for (const auto test : {by_hand, who_comes_first, own_time_server, zones, from_a_time_station,
                            a_time_station_that_ends_early, reading_nmea, a_receiver}) {
        new_root();
        test();
    }
    return checks_failed();
}
