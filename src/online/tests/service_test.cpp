// The program itself, as the others meet it: every name at once, killed in the middle, and started again.
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>

#include "common/paths.hpp"
#include "world.hpp"

using namespace ox::online;

namespace {
class Program {
public:
    Program() {
        char name[] = "ox62-online";
        char* arguments[] = {name, nullptr};
        if (posix_spawn(&pid_, OX62_ONLINE, nullptr, nullptr, arguments, environ)) CHECK(false);
    }
    ~Program() { end(SIGKILL); }
    int end(int signal) {
        if (!pid_) return 0;
        int status = 0;
        kill(pid_, signal);
        waitpid(pid_, &status, 0);
        pid_ = 0;
        return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    }

private:
    pid_t pid_ = 0;
};

const std::vector<std::string> names{"Activity", "Bands",    "Explore", "Flights",
                                     "Online",   "Reporter", "Weather"};
}  // namespace

int main() {
    ox::Loop loop;
    PretendSite site;
    setenv("OX62_ONLINE_TEST_PORT", std::to_string(site.port()).c_str(), 1);
    site.answer("/hamqth/api/v2/spots", [](const Asked&) {
        char now[40];
        const time_t t = std::time(nullptr);
        std::strftime(now, sizeof now, "%Y-%m-%dT%H:%M:%SZ", gmtime(&t));
        return Answered{200, json{{"spots",
                                   {{{"spotter", "1Q5XYZ"},
                                     {"dxcall", "1Q0ABC"},
                                     {"freq", 14020},
                                     {"mode", "CW"},
                                     {"time", now}}}}}
                                 .dump()};
    });
    PretendRadio radio(loop);
    PretendSettings settings(loop, json::object());
    PretendStations stations(loop);
    PretendLogbook logbook(loop);
    stations.home("IO91WM");

    auto program = std::make_unique<Program>();
    std::map<std::string, std::unique_ptr<Person>> ask;
    for (const auto& n : names) ask[n] = std::make_unique<Person>(loop, n);
    const auto all_there = [&] {
        return wait_for(loop, 10'000, [&] {
            return std::all_of(names.begin(), names.end(), [&](const auto& n) { return ask[n]->them_there; });
        });
    };
    CHECK(all_there());

    // Nobody can send anything here, and nonsense does no harm.
    for (const auto& n : names) {
        for (const ox::Door door : {ox::Door::change, ox::Door::send})
            CHECK(!ask[n]->them.wait(door, "open").ok);
        for (const char* what : {"sync", "site_test", "certificate", "picture_change", "picture_delete"})
            for (const json& odd :
                 {json{{"site", 5}, {"file", 7}, {"name", 1}}, json::array(), json("x"), json()})
                CHECK(!ask[n]->ask(ox::Door::change, what, odd).ok);
        for (const char* what : {"state", "reports", "counts", "you", "beacons", "explore", "hears_me",
                                 "aircraft", "forecast", "charts", "ships", "pictures", "sites", "callbook"})
            for (const json& odd :
                 {json{{"show", 5}, {"max", -1}, {"from", -7}, {"skip", -3}},
                  json{{"show", "x"}, {"max", 1e18}, {"call", 7}}, json::array({1}), json("x"), json()})
                ask[n]->ask(ox::Door::look, what, odd);
        for (const char* what : {"open", "close", "check", "listen", "band", "follow", "explored", "range",
                                 "update", "area", "frequency", "channel", "straighten", "opened"})
            for (const json& odd : {json{{"on", 5}, {"name", 7}, {"call", {1}}, {"id", 5}, {"show", 1}},
                                    json::array(), json("x")})
                ask[n]->ask(ox::Door::listen, what, odd);
    }
    CHECK(all_there());

    ask["Activity"]->listen("open", {{"show", "nearby"}});
    CHECK(wait_for(loop, 10'000, [&] { return ask["Activity"]->look("reports")["total"] == 1; }));

    // It falls over while it has the radio. Radio sees that it has gone, and nothing is left of it but what
    // it had fetched.
    CHECK_EQ(ask["Bands"]->listen("listen", {{"on", true}}), "");
    CHECK(wait_for(loop, 5000, [&] { return radio.state["mode"] == "cw"; }));
    program->end(SIGKILL);
    CHECK(wait_for(loop, 5000,
                   [&] { return radio.state["borrowed"].is_null() && radio.state["mode"] == "usb"; }));
    CHECK(wait_for(loop, 5000, [&] { return !ask["Bands"]->them_there; }));
    const int asked = site.count("/hamqth");
    program = std::make_unique<Program>();
    CHECK(all_there());
    CHECK_EQ(ask["Activity"]->look("reports")["total"], 1);
    CHECK_EQ(ask["Bands"]->look("beacons")["listening"], false);
    CHECK_EQ(radio.count("borrow"), 1);  // it doesn't go on by itself
    wait_for(loop, 1000);
    CHECK_EQ(site.count("/hamqth"), asked);

    // And it ends in good time when it's told to.
    const auto began = std::chrono::steady_clock::now();
    CHECK_EQ(program->end(SIGTERM), 0);
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(2));
    return checks_failed();
}
