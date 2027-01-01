// Updates: from a GitHub and a RAUC of our own.
#include "../updates.hpp"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "../files.hpp"
#include "check.hpp"
#include "common/paths.hpp"
#include "fake_others.hpp"
#include "radio.hpp"

using namespace ox;
using namespace ox::system;

namespace {
void put(const std::string& path, const std::string& text) {
    std::filesystem::create_directories(std::filesystem::path(place(path)).parent_path());
    std::ofstream(place(path)) << text;
}

struct World {
    Loop loop;
    Bus theirs{loop}, ours{loop};
    FakeRadio radio;
    FakeSystemd systemd{theirs};
    FakeRauc rauc{theirs};
    FakeServer github;
    std::string bundle = std::string(300'000, 'x');
    Kept kept;
    Units units{ours};
    Screen screen{ours};
    Remote installer{ours, "de.pengutronix.rauc"};
    Trial trial;
    Power power{80, false};
    Updates updates;

    explicit World(const std::string& copy = "A", const std::string& version = "1.0.0",
                   const std::string& start = "one")
        : radio(theirs, json::object()),
          trial((put("/proc/cmdline", copy.empty() ? "" : "console=tty0 rauc.slot=" + copy + " ro\n"),
                 put("/proc/sys/kernel/random/boot_id", start + "\n"), ours),
                kept, installer, screen, version, Millis(150)),
          updates(
              ours, kept, units, screen, trial, installer, version, github.address() + "/releases",
              [this] { return power; }, [] {},
              {Millis(600'000), Millis(600'000), Millis(600'000), Millis(50)}) {
        github.set("/bundle", {bundle});
        release("1.1.0");
        std::filesystem::create_directories(paths::data("updates"));
    }
    json entry(const std::string& version, const std::string& tag = "v") {
        return {{"tag_name", tag + version},
                {"body", "The clock can be set from a GPS.\r\nAnd more."},
                {"assets", json::array({{{"name", "SHA256SUMS"},
                                         {"size", 100},
                                         {"browser_download_url", github.address() + "/sums"}},
                                        {{"name", "ox62-" + version + ".raucb"},
                                         {"size", bundle.size()},
                                         {"browser_download_url", github.address() + "/bundle"}}})}};
    }
    void release(const std::string& version) {
        github.set("/releases", {json::array({entry(version)}).dump()});
    }
    std::string file(const std::string& version = "1.1.0") {
        return paths::data("updates/ox62-" + version + ".raucb");
    }
    std::string finished() {
        CHECK(until(loop, [&] { return !updates.status()["result"].is_null(); }, Millis(5000)));
        wait(loop, Millis(30));
        return updates.status()["result"]["words"];
    }
    std::string check() {
        updates.check(true);
        return finished();
    }
    std::string install() {
        try {
            updates.install();
        } catch (const Refused& e) {
            return e.what();
        }
        return finished();
    }
};

void which_is_newer() {
    CHECK(newer("1.0.1", "1.0.0") && newer("1.10.0", "1.9.9") && newer("2.0.0", "1.99.99") &&
          newer("1.0.0.1", "1.0.0"));
    CHECK(!newer("1.0.0", "1.0.0") && !newer("1.0.0", "1.0.1") && !newer("", "1.0.0"));
}

// Going back isn't offered, and isn't done either when somebody asks.
void nothing_to_go_back_to(World& w) {
    CHECK(w.updates.status()["spare"].is_null());
    try {
        w.updates.go_back();
        CHECK(false);
    } catch (const Refused& e) {
        CHECK_EQ(std::string(e.what()), "There's no older version on the card.");
    }
}

void looking() {
    World w;
    CHECK_EQ(w.install(), "Check for updates first.");
    CHECK(w.updates.status()["ready"].is_null());
    CHECK_EQ(w.check(), "OX62 1.1.0 is ready to install.");
    const json ready = w.updates.status()["ready"];
    CHECK_EQ(ready["what"].get<std::string>(), "The clock can be set from a GPS.");
    CHECK_EQ(ready["bytes"].get<int>(), 300'000);
    CHECK(w.updates.status()["checked"].is_number());
    // It says what it is, and nothing else about us.
    const std::string request = w.github.requests().at(0);
    CHECK_EQ(request, "GET /releases HTTP/1.1\r\nHost: " + w.github.address().substr(7) +
                          "\r\nUser-Agent: OX62/" OX62_VERSION "\r\nAccept: */*\r\n\r\n");

    // The newest one of the list counts, whatever is around it.
    json draft = w.entry("9.0.0"), early = w.entry("8.0.0"), empty = w.entry("7.0.0");
    draft["draft"] = true, early["prerelease"] = true, empty["assets"] = json::array();
    w.github.set("/releases", {json::array({{{"tag_name", "stations"}, {"assets", json::array()}},
                                            5,
                                            "x",
                                            json::object(),
                                            draft,
                                            early,
                                            empty,
                                            w.entry("1.2.0"),
                                            w.entry("1.10.0", ""),
                                            w.entry("1.9.0")})
                                   .dump()});
    CHECK_EQ(w.check(), "OX62 1.10.0 is ready to install.");
    w.release("1.0.0");
    CHECK_EQ(w.check(), "OX62 is up to date.");
    CHECK(w.updates.status()["ready"].is_null());
    CHECK_EQ(w.install(), "OX62 is up to date.");
    for (const char* odd :
         {"[]", "{}", "null", "[[]]", R"([{"tag_name":3}])", R"([{"tag_name":"v../../x","assets":[]}])"}) {
        w.github.set("/releases", {odd});
        CHECK_EQ(w.check(), "OX62 is up to date.");
    }
    w.github.set("/releases", {"", std::string::npos, 500});
    CHECK_EQ(w.check(), "Couldn't reach the internet. Try again later.");
}

void installing() {
    put("/data/ox62/updates/ox62-0.9.0.raucb", "left over");
    World w;
    w.check();
    w.power = {15, false};
    CHECK_EQ(w.install(), "Plug the radio in first.");
    w.power = {15, true};
    CHECK_EQ(w.install(), "OX62 1.1.0 is installed. It starts when you restart.");
    CHECK_EQ(w.rauc.log[0], "install " + w.file());
    CHECK(w.radio.told("OX62 1.1.0 is installed. It starts when you restart."));
    CHECK(std::filesystem::is_empty(paths::data("updates")));
    CHECK(w.updates.status()["ready"].is_null());
    CHECK_EQ(w.updates.status()["restart"].get<std::string>(), "1.1.0");
    // It never restarts by itself.
    CHECK(std::ranges::find(w.systemd.log, "start reboot.target") == w.systemd.log.end());
    CHECK_EQ(w.check(), "OX62 is up to date.");
}

void installing_goes_wrong() {
    World w;
    w.kept.set("versions", {{"A", "1.0.0"}, {"B", "0.9.0"}});
    w.check();
    w.rauc.refuses = "signature verification failed: self-signed certificate";
    CHECK_EQ(w.install(), "This update isn't from OX62, so it wasn't installed.");
    CHECK(!std::filesystem::exists(w.file()));
    w.rauc.refuses = "Version mismatch: Expected at least '1.0.0' but bundle manifest has '0.9.9'";
    CHECK_EQ(w.install(), "This update is older than your OX62, so it wasn't installed.");
    // Nothing was written, so what is on the other copy still is.
    CHECK_EQ(w.updates.status()["spare"]["version"].get<std::string>(), "0.9.0");
    w.rauc.refuses = "";
    w.rauc.result = 1;
    w.rauc.error = "Installation error: Failed writing slot: Input/output error";
    CHECK_EQ(w.install(), "The card couldn't be written. The old version is still fine.");
    CHECK(w.updates.status()["ready"].is_object());  // to try again
    CHECK(w.updates.status()["restart"].is_null() && w.kept.get("trying").is_null());
    nothing_to_go_back_to(w);
}

void not_a_radio() {
    World w("");
    w.check();
    CHECK_EQ(w.install(), "This isn't a radio, so nothing can be installed.");
}

size_t downloads_of(FakeServer& server) {
    const auto all = server.requests();
    return size_t(std::ranges::count_if(all, [](const auto& r) { return r.starts_with("GET /bundle"); }));
}

void cut_off_twice() {
    World w;
    w.check();
    w.github.set("/bundle", {w.bundle, 110'000});
    CHECK_EQ(w.install(), "OX62 1.1.0 is installed. It starts when you restart.");
    CHECK_EQ(downloads_of(w.github), 3u);
    CHECK(w.github.requests().back().find("Range: bytes=220000-") != std::string::npos);
}

void cut_off_too_often() {
    World w;
    w.check();
    w.github.set("/bundle", {w.bundle, 10'000});
    CHECK_EQ(w.install(), "The download stopped.");
    CHECK_EQ(downloads_of(w.github), 3u);
    CHECK_EQ(std::filesystem::file_size(w.file()), 30'000u);  // it stays, for the next press
    CHECK_EQ(w.rauc.log.size(), 0u);
    w.github.set("/bundle", {w.bundle});
    CHECK_EQ(w.install(), "OX62 1.1.0 is installed. It starts when you restart.");
}

// Another file than the one we were told of.
void too_much() {
    World w;
    w.check();
    w.github.set("/bundle", {std::string(400'000, 'y')});
    CHECK_EQ(w.install(), "The download stopped.");
    CHECK(!std::filesystem::exists(w.file()));
    CHECK_EQ(w.rauc.log.size(), 0u);
}

void stopping() {
    World w;
    w.kept.set("versions", {{"A", "1.0.0"}, {"B", "0.9.0"}});
    CHECK(w.updates.status()["spare"].is_object());
    w.check();
    w.rauc.silent = true;
    w.updates.install();
    CHECK(until(w.loop, [&] {
        const json job = w.updates.status()["job"];
        return job.is_object() && job["step"] == "install" && job["percent"] == 99;
    }));
    w.updates.stop();
    CHECK(until(w.loop, [&] { return !w.systemd.log.empty(); }));
    CHECK_EQ(w.systemd.log.back(), "stop rauc.service");
    CHECK(w.updates.status()["job"].is_null() && w.updates.status()["restart"].is_null());
    nothing_to_go_back_to(w);
    CHECK_EQ(w.systemd.log.size(), 1u);
}

// RAUC crashes, or is stopped, and so never says that it's done.
void installer_goes() {
    World w;
    w.check();
    w.rauc.silent = true;
    w.updates.install();
    CHECK(until(w.loop, [&] {
        const json job = w.updates.status()["job"];
        return job.is_object() && job["step"] == "install" && job["percent"] == 99;
    }));
    sd_bus_release_name(w.theirs.raw(), "de.pengutronix.rauc");
    CHECK_EQ(w.finished(), "The card couldn't be written. The old version is still fine.");
    CHECK(w.updates.status()["job"].is_null() && w.updates.status()["restart"].is_null());
    w.rauc.silent = false;
    sd_bus_request_name(w.theirs.raw(), "de.pengutronix.rauc", 0);
    CHECK_EQ(w.install(), "OX62 1.1.0 is installed. It starts when you restart.");
}

// It can take curl long to stop. The loop doesn't wait for that, and another request can begin at once.
void stopping_a_silent_server() {
    const int silent = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_in here{};
    here.sin_family = AF_INET;
    here.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof here;
    CHECK(!bind(silent, reinterpret_cast<sockaddr*>(&here), size) && !listen(silent, 8) &&
          !getsockname(silent, reinterpret_cast<sockaddr*>(&here), &size));
    Loop loop;
    FakeServer github;
    github.set("/", {"hello"});
    std::string got;
    auto fetch =
        std::make_unique<Fetch>(loop, Request{"http://127.0.0.1:" + std::to_string(ntohs(here.sin_port))},
                                nullptr, [&](const Fetched&) { got = "from the silent one"; });
    wait(loop, Millis(100));
    const auto began = std::chrono::steady_clock::now();
    fetch.reset();
    CHECK(std::chrono::steady_clock::now() - began < Millis(500));
    fetch = std::make_unique<Fetch>(loop, Request{github.address()}, nullptr,
                                    [&](const Fetched& f) { got = f.text; });
    CHECK(until(loop, [&] { return !got.empty(); }));
    CHECK_EQ(got, "hello");
    close(silent);
}

// What we have kept mustn't stop System from starting, whatever it is.
void odd_kept() {
    for (const char* odd :
         {R"({"trying":{}})", R"({"trying":{"copy":5,"start":[],"version":{}},"versions":{"A":1,"B":2}})",
          R"({"trying":[1],"versions":[]})", R"({"trying":{"copy":"B","start":"x"},"versions":"x"})"}) {
        put("/data/ox62/system/kept.json", odd);
        World w;
        Service sound(w.theirs, "Sound");
        sound.start();
        CHECK_EQ(w.trial.version_on("A"), "1.0.0");
        CHECK(until(w.loop, [&] { return !w.rauc.log.empty(); }));
    }
}

void proving() {
    {
        World w;
        w.check();
        w.install();
    }
    {
        // System itself starts again before the radio does: nothing has failed yet.
        World w;
        wait(w.loop, Millis(300));
        CHECK(w.radio.tells.empty());
    }
    {
        World w("B", "1.1.0", "two");
        wait(w.loop, Millis(300));
        CHECK_EQ(w.rauc.log.size(), 0u);  // Sound isn't there, so nothing is proved
        {
            Bus bus(w.loop);
            Service sound(bus, "Sound");
            sound.start();
            wait(w.loop, Millis(80));
        }
        wait(w.loop, Millis(100));  // it stopped, so the time begins again
        CHECK_EQ(w.rauc.log.size(), 0u);
        Bus bus(w.loop);
        Service sound(bus, "Sound");
        sound.start();
        w.rauc.busy = true;
        wait(w.loop, Millis(200));
        w.rauc.busy = false;
        CHECK(until(w.loop, [&] { return w.radio.told("OX62 1.1.0 is working."); }));
        CHECK(w.rauc.log == std::vector<std::string>{"mark good booted"});
        CHECK_EQ(w.updates.status()["spare"]["version"].get<std::string>(), "1.0.0");
    }
    World later("B", "1.1.0", "three");
    Service sound(later.theirs, "Sound");
    sound.start();
    CHECK(until(later.loop, [&] { return !later.rauc.log.empty(); }));
    wait(later.loop, Millis(50));
    CHECK(later.radio.tells.empty());  // said once
}

void failing() {
    {
        World w;
        w.check();
        w.install();
    }
    {
        World w("A", "1.0.0", "five");  // three starts later
        CHECK(until(w.loop,
                    [&] { return w.radio.told("OX62 1.1.0 didn't start properly, so 1.0.0 is back."); }));
        nothing_to_go_back_to(w);
    }
    World next("A", "1.0.0", "six");
    wait(next.loop, Millis(300));
    CHECK(next.radio.tells.empty());
    nothing_to_go_back_to(next);
}

// Settings has a row "Stay on 1.0.0" while another version would start next by itself.
void what_starts_next() {
    const auto next = [](World& w) { return w.updates.status()["next_start"]; };
    {
        World w("A", "1.0.0");
        CHECK_EQ(next(w), json());  // nobody has said yet
        CHECK(until(w.loop, [&] { return next(w) == "1.0.0"; }));
        w.check();
        w.install();
        CHECK_EQ(next(w), json("1.1.0"));
    }
    // VOL was held: this copy runs, and the other one still starts first. Also after System began again.
    {
        World w("A", "1.0.0", "two");
        w.rauc.primary = "system.1";
        CHECK(until(w.loop, [&] { return next(w) == "1.1.0"; }));
        CHECK_EQ(w.updates.status()["restart"], json());
        w.updates.stay();
        CHECK(until(w.loop, [&] { return next(w) == "1.0.0"; }));
        CHECK_EQ(w.updates.status()["spare"]["version"].get<std::string>(), "1.1.0");  // it never failed
    }
    // A name that isn't ours, or one that nobody knows the version of.
    for (const char* name : {"system.1", "rootfs.0", ""}) {
        World odd("A", "1.0.0", "three");
        odd.kept.set("versions", {{"A", "1.0.0"}});
        odd.rauc.primary = name;
        wait(odd.loop, Millis(200));
        CHECK_EQ(next(odd), json());
    }
    World computer("");
    wait(computer.loop, Millis(200));
    CHECK_EQ(next(computer), json());
}

void going_back() {
    World w("B", "1.1.0");
    nothing_to_go_back_to(w);
    w.kept.set("versions", {{"A", "1.0.0"}, {"B", "1.1.0"}});
    put("/var/lib/system-copies/settings-A.db", "x");
    CHECK(w.updates.status()["spare"]["settings_from"].is_number());
    // Or it's this one that has to stay, after VOL was held to start it.
    w.updates.stay();
    CHECK(until(w.loop, [&] { return w.updates.status()["result"].is_object(); }));
    CHECK_EQ(w.rauc.log.back(), "mark active booted");
    CHECK_EQ(w.updates.status()["result"]["ok"], json(true));
    CHECK(w.kept.get("trying").is_null());
    CHECK(w.systemd.log.empty());
    w.updates.go_back();
    CHECK(until(w.loop, [&] { return !w.systemd.log.empty(); }));
    CHECK_EQ(w.rauc.log.back(), "mark active other");
    CHECK_EQ(w.systemd.log.back(), "start reboot.target");
}
}  // namespace

int main() {
    for (const auto test :
         {which_is_newer, looking, installing, installing_goes_wrong, not_a_radio, cut_off_twice,
          cut_off_too_often, too_much, stopping, installer_goes, stopping_a_silent_server, odd_kept, proving,
          failing, what_starts_next, going_back}) {
        new_root();
        test();
    }
    return checks_failed();
}
