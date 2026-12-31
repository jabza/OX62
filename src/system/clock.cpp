#include "clock.hpp"

#include <fcntl.h>
#include <linux/rtc.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <cmath>
#include <cstdlib>
#include <ctime>
#include <filesystem>

#include "common/log.hpp"
#include "files.hpp"
#include "places.hpp"

namespace ox::system {
namespace {
constexpr double hour = 3600, minute = 60;
constexpr double first_year = 1767225600;  // 2026: a clock that says less was never set
constexpr const char* timesync = "systemd-timesyncd.service";

// "2026-12-31" with '-', "14:05" with ':'. Nothing if it isn't like that.
std::optional<std::vector<int>> numbers(const std::string& text, char between) {
    std::vector<int> out(1);
    for (const char c : text) {
        if (c == between)
            out.push_back(0);
        else if (c >= '0' && c <= '9' && out.back() < 10000)
            out.back() = out.back() * 10 + (c - '0');
        else
            return {};
    }
    return out;
}
}  // namespace

double clock_now() {
    timespec t{};
    clock_gettime(CLOCK_REALTIME, &t);
    return double(t.tv_sec) + double(t.tv_nsec) / 1e9;
}

void set_clock(double unix_time) {
    if (std::getenv("OX62_ROOT")) return;
    const double whole = std::floor(unix_time);
    const timespec t{time_t(whole), long((unix_time - whole) * 1e9)};
    if (clock_settime(CLOCK_REALTIME, &t)) return log_warning("The clock couldn't be set");
    const int fd = open("/dev/rtc0", O_WRONLY | O_CLOEXEC);
    if (fd < 0) return log_warning("The clock chip isn't there");
    tm utc{};
    gmtime_r(&t.tv_sec, &utc);
    rtc_time chip{utc.tm_sec, utc.tm_min, utc.tm_hour, utc.tm_mday, utc.tm_mon, utc.tm_year, 0, 0, 0};
    if (ioctl(fd, RTC_SET_TIME, &chip)) log_warning("The clock chip couldn't be set");
    close(fd);
}

Clock::Clock(Bus& bus, Settings& settings, Kept& kept, Units& units, Screen& screen,
             std::function<void()> changed, std::function<void(double)> set)
    : loop_(bus.loop()),
      settings_(settings),
      kept_(kept),
      units_(units),
      screen_(screen),
      changed_(std::move(changed)),
      set_(std::move(set)),
      digital_(bus, "Digital") {
    // What Linux read from the clock chip at the start.
    if (std::atof(read_line(place("/sys/class/rtc/rtc0/since_epoch")).c_str()) > first_year) by_ = "chip";
    apply_zone();
    settings_.on("clock.", [this](const std::string& name, const json&) {
        if (name == "clock.zone") apply_zone();
        if (name == "clock.auto" || name == "clock.server") follow_internet();
    });
    digital_.follow("time_station", [this](const json& state) { on_station(state); });
    digital_.on_presence([this](bool there) {
        if (!there) on_station({{"step", "failed"}});
    });
    loop_.every(Millis(5000), [this] { look_at_internet(); });
    loop_.every(Millis(30'000), [this] { apply_zone(); });  // summer time comes and goes
}

// ---- The internet: systemd-timesyncd does the work

void Clock::follow_internet() {
    const bool automatic = settings_.get("clock.auto", true);
    const std::string server = settings_.get("clock.server", std::string());
    if (automatic == automatic_ && server == server_) return;
    const bool new_server = server != server_;
    server_ = server;
    automatic_ = automatic;
    if (new_server) {
        const std::string file = place("/run/systemd/timesyncd.conf.d/ox62-server.conf");
        std::error_code e;
        if (server.empty() || server.find_first_of("\n\r") != std::string::npos) {
            std::filesystem::remove(file, e);
        } else {
            std::filesystem::create_directories(std::filesystem::path(file).parent_path(), e);
            write_file(file, "[Time]\nNTP=" + server + "\n", 0644);
        }
    }
    if (automatic)
        units_.restart(timesync);
    else
        units_.stop(timesync);
    changed_();
}

void Clock::look_at_internet() {
    // timesyncd touches this file each time it has set the clock.
    struct stat s {};
    if (stat(place("/run/systemd/timesync/synchronized").c_str(), &s)) return;
    const double when = double(s.st_mtim.tv_sec);
    if (when == synced_) return;
    synced_ = when;
    was_set("internet", when);
}

// ---- Everyone else

bool Clock::fresh(const std::string& by, double seconds) const {
    return by_ == by && std::abs(clock_now() - when_) < seconds;
}

void Clock::was_set(const std::string& by, double when) {
    by_ = by;
    when_ = when;
    apply_zone();
    changed_();
}

void Clock::from_gps(double ahead_s) {
    if (!settings_.get("clock.auto", true) || !settings_.get("gps.clock", true) || fresh("internet", hour))
        return;
    if (std::abs(ahead_s) > 0.3) set_(clock_now() + ahead_s);
    was_set("gps", clock_now());
}

void Clock::from_phone(double unix_ms, double round_trip_ms) {
    if (!settings_.get("clock.auto", true) || fresh("internet", hour) || fresh("gps", 10 * minute)) return;
    // Half of the way there and back is how old the time is when it gets here, give or take that same half.
    if (round_trip_ms < 0 || round_trip_ms > 1000 || unix_ms / 1000 < first_year) return;
    const double now = unix_ms / 1000 + round_trip_ms / 2000;
    if (std::abs(now - clock_now()) > 0.3) set_(now);
    was_set("phone", now);
}

void Clock::by_hand(const json& args) {
    const time_t now = time(nullptr);
    tm here{};
    localtime_r(&now, &here);
    if (args.contains("date")) {
        const auto d = numbers(args["date"], '-');
        if (!d || d->size() != 3 || (*d)[0] < 2026 || (*d)[0] > 2099) throw Refused("That isn't a date.");
        here.tm_year = (*d)[0] - 1900, here.tm_mon = (*d)[1] - 1, here.tm_mday = (*d)[2];
    } else {
        const auto t = numbers(args.at("time"), ':');
        if (!t || t->size() != 2 || (*t)[0] > 23 || (*t)[1] > 59) throw Refused("That isn't a time.");
        here.tm_hour = (*t)[0], here.tm_min = (*t)[1], here.tm_sec = 0;
    }
    here.tm_isdst = -1;
    const tm wanted = here;
    const time_t then = mktime(&here);
    // mktime() makes the 3rd of March out of the 31st of February.
    if (here.tm_mday != wanted.tm_mday || here.tm_mon != wanted.tm_mon) throw Refused("That isn't a date.");
    set_(double(then));
    was_set("hand", double(then));
}

// ---- A time station. Digital modes listens; the clock is ours.

void Clock::from_radio() {
    digital_.listen("time_station_start", json::object(), [this](const Answer& a) {
        if (!a.ok) on_station({{"step", "failed"}, {"words", a.error}});
    });
    progress_ = {{{"what", "time_station"}, {"step", "starting"}}, nullptr};
    changed_();
}

void Clock::stop_radio() {
    digital_.listen("time_station_stop");
    progress_ = {};
    changed_();
}

void Clock::on_station(const json& state) {
    if (!progress_.job.is_object() || !state.is_object()) return;
    const std::string step = state.value("step", "");
    if (step != "done" && step != "failed") {
        progress_.job.update(state);
        return changed_();
    }
    std::string words =
        state.value("words", "No time station heard. Try again later, or from another place.");
    if (step == "done") {
        const double ahead = state.at("ahead_s");
        const std::string name = state.value("name", "a time station");
        if (std::abs(ahead) < 0.05) {
            words = "The clock was already right.";
        } else {
            char text[120];
            std::snprintf(text, sizeof text, "Clock set from %s. It was %.1f s %s.", name.c_str(),
                          std::abs(ahead), ahead > 0 ? "slow" : "fast");
            words = text;
            set_(clock_now() + ahead);
        }
        was_set("radio", clock_now());
    }
    progress_ = {nullptr, {{"what", "time_station"}, {"ok", step == "done"}, {"words", words}}};
    screen_.tell(words, step == "done" ? "ok" : "warn");
    changed_();
}

// ---- Where you are

void Clock::set_zone_here(const std::string& zone) {
    if (is_time_zone(zone)) kept_.set("zone", zone);
    apply_zone();
}

void Clock::apply_zone() {
    std::string zone = settings_.get("clock.zone", std::string("auto"));
    if (zone == "auto") zone = kept_.get("zone", "UTC");
    if (!is_time_zone(zone)) zone = "UTC";
    setenv("TZ", zone.c_str(), 1);
    tzset();
    const time_t now = time(nullptr);
    tm here{};
    localtime_r(&now, &here);
    const bool same = here.tm_gmtoff == offset_s_;
    offset_s_ = int(here.tm_gmtoff);
    if (!same) changed_();
}

json Clock::status() const {
    const time_t now = time(nullptr);
    tm here{};
    localtime_r(&now, &here);
    char date[16], clock[8];
    std::strftime(date, sizeof date, "%Y-%m-%d", &here);
    std::strftime(clock, sizeof clock, "%H:%M", &here);
    const char* zone = std::getenv("TZ");
    return {{"time", now},
            {"zone", zone ? zone : "UTC"},
            {"offset_s", offset_s_},
            {"date", date},
            {"clock", clock},
            {"set_by", by_.empty() ? json() : json(by_)},
            {"set_at", when_ > 0 ? json(int64_t(when_)) : json()},
            {"job", progress_.job},
            {"result", progress_.result}};
}
}  // namespace ox::system
