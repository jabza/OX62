// The whole service, with pretend ones around it: what people press, what MCP may and may not, and that the
// radio is as it was afterwards, whatever went wrong.
#include <algorithm>

#include "pretend.hpp"
#include "scanner/scanner.hpp"

using namespace ox;
using namespace ox::scanner;

namespace {
struct Test {
    std::uintmax_t cleared = std::filesystem::remove_all(paths::data("watch"));
    Loop loop;
    World world;
    PretendSettings settings{loop};
    PretendStations stations{loop};
    PretendSound sound{loop};
    PretendRadio radio{loop, world};
    std::unique_ptr<Bus> bus = std::make_unique<Bus>(loop);
    std::unique_ptr<Scanner> scanner = std::make_unique<Scanner>(*bus);
    Person display{loop, "Display"}, mcp{loop, "Mcp"};

    Test() { wait_for(loop, 200); }
    // Whatever happened in between, nothing may have been sent.
    ~Test() { CHECK_EQ(radio.sent, 0); }

    bool until(const std::function<bool()>& fn, int ms = 8000) { return wait_for(loop, ms, fn); }
    json state() { return display.look("state"); }
    bool is(const std::string& state, int ms = 8000) {
        for (const auto end = std::chrono::steady_clock::now() + Millis(ms);
             std::chrono::steady_clock::now() < end; wait_for(loop, 10))
            if (this->state()["state"] == state) return true;
        return false;
    }
    int64_t hz() const { return radio.state["hz"]; }
    bool borrowed() const { return !radio.state["borrowed"].is_null(); }
    void crash() {
        scanner.reset();
        bus.reset();
    }
};

const json three{{{"id", 1}, {"hz", 7'100'000}, {"mode", "lsb"}, {"name", "One"}},
                 {{"id", 2}, {"hz", 118'500'000}, {"mode", "am"}, {"name", ""}},
                 {{"id", 3}, {"hz", 3'600'000}, {"mode", "lsb"}, {"name", "Three"}}};

void a_scan() {
    Test t;
    CHECK_EQ(t.state()["cannot_start"], "no_memories");
    CHECK_EQ(t.display.listen("start"), "No memories yet. GEN, then Memory, saves one.");
    CHECK(!t.borrowed());
    t.settings.save(three);
    t.display.listen("stop_level", {{"level", "s7"}});
    t.display.listen("wait", {{"s", 2}});
    json s = t.state();
    CHECK_EQ(s["total"], 3);
    CHECK_EQ(s["state"], "stopped");
    CHECK_EQ(s["cannot_start"], "");
    CHECK_EQ(s["stop_dbm"], -85.0);

    CHECK_EQ(t.display.listen("start"), "");
    CHECK(t.until([&] { return t.hz() != 14'200'000; }));
    CHECK_EQ(t.radio.hold["no_sending"], true);
    CHECK_EQ(t.radio.hold["touch"], "share");
    CHECK(t.until([&] { return t.radio.quiet(); }));
    CHECK_EQ(t.state()["state"], "looking");
    CHECK(t.until([&] { return t.state()["round"] >= 2; }));
    CHECK(t.state()["round_s"] >= 1);
    // Somebody turns the volume up, and Radio forgets what was laid over it.
    t.radio.over.erase("radio.volume");
    CHECK(!t.radio.quiet());
    t.settings.set("radio.volume", 45);
    CHECK(t.until([&] { return t.radio.quiet(); }));

    // Somebody comes on air.
    t.world.talks = {{118'500'000, -60}};
    CHECK(t.is("on_air"));
    CHECK(t.until([&] { return !t.radio.quiet(); }));
    CHECK_EQ(t.radio.over["radio.volume"], 45);
    CHECK_EQ(t.hz(), 118'500'000);
    CHECK(t.until([&] { return t.state()["heard"][0]["name"] == "Tower"; }));
    s = t.state();
    CHECK_EQ(s["hz"], 118'500'000);
    CHECK_EQ(s["position"], 2);
    CHECK_EQ(s["heard"].size(), 1u);
    CHECK_EQ(s["heard"][0]["live"], true);
    CHECK_EQ(s["heard"][0]["times"], 1);
    CHECK(s["heard"][0]["peak_dbm"] >= -61);
    // The volume is theirs, also here.
    t.settings.values["radio.volume"] = 12;
    t.settings.me.changed("settings", {{"radio.volume", 12}});

    // Two seconds after the last word it goes on, as loud as they want it at the next one.
    t.world.talks.clear();
    CHECK(t.is("looking"));
    CHECK(t.until([&] { return t.radio.quiet(); }));
    t.world.talks = {{118'500'000, -60}};
    CHECK(t.is("on_air"));
    CHECK(t.until([&] { return t.radio.over["radio.volume"] == 12; }));
    CHECK_EQ(t.state()["heard"][0]["times"], 2);

    // Ignored, and everybody else too.
    CHECK_EQ(t.display.listen("ignore", {{"hz", 118'500'000}, {"on", true}}), "");
    CHECK(t.is("looking"));
    CHECK_EQ(t.state()["heard"][0]["ignored"], true);
    CHECK(!t.is("on_air", 1500));
    for (const int64_t hz : {7'100'000, 3'600'000}) t.display.listen("ignore", {{"hz", hz}, {"on", true}});
    CHECK(t.is("stopped"));
    CHECK_EQ(t.state()["cannot_start"], "all_ignored");
    CHECK_EQ(t.state()["why"], "You ignore them all. Choose one, then press Use again.");
    CHECK(t.until([&] { return !t.borrowed(); }));
    CHECK_EQ(t.hz(), 14'200'000);
    t.display.listen("ignore", {{"hz", 118'500'000}, {"on", false}});
    CHECK_EQ(t.state()["cannot_start"], "");
    CHECK_EQ(t.display.listen("start"), "");
    CHECK(t.is("on_air"));

    // Close: everything as it was.
    CHECK_EQ(t.display.listen("close"), "");
    CHECK(t.until([&] { return !t.borrowed(); }));
    CHECK_EQ(t.hz(), 14'200'000);
    CHECK_EQ(t.radio.state["mode"], "usb");
    // And remembered for good.
    CHECK(t.until([&] { return t.settings.kept.is_object() && t.settings.kept.contains("level"); }));
    CHECK_EQ(t.settings.kept["level"], "s7");
    CHECK_EQ(t.settings.kept["wait_s"], 2);
}

void listen_to_one() {
    Test t;
    t.settings.save(three);
    t.display.listen("stop_level", {{"level", "s7"}});
    t.world.talks = {{118'500'000, -60}};
    t.display.listen("start");
    CHECK(t.is("on_air"));
    // On the one that's on air it stays where it is, and now it's theirs.
    const int tunes = t.radio.count("tune");
    CHECK_EQ(t.display.listen("listen_to", {{"hz", 118'500'000}}), "");
    CHECK(t.until([&] { return !t.borrowed(); }));
    CHECK_EQ(t.radio.count("tune"), tunes);
    CHECK_EQ(t.radio.own["hz"], 118'500'000);
    CHECK_EQ(t.state()["state"], "listening");
    // Another one, without having the radio.
    CHECK_EQ(t.display.listen("listen_to", {{"hz", 3'600'000}}), "");
    CHECK(t.until([&] { return t.hz() == 3'600'000; }));
    CHECK_EQ(t.radio.state["mode"], "lsb");
    CHECK(!t.borrowed());
    // Carry on, and then close while it looks: back to the very first place.
    t.world.talks.clear();
    CHECK_EQ(t.display.listen("carry_on"), "");
    CHECK(t.is("looking"));
    CHECK(t.until([&] { return t.borrowed() && t.hz() != 3'600'000; }));
    t.display.listen("close");
    CHECK(t.until([&] { return !t.borrowed() && t.hz() == 14'200'000; }));
    CHECK_EQ(t.radio.state["mode"], "usb");

    // With Listen to as the last thing they did, they stay there.
    t.display.listen("open");
    t.display.listen("listen_to", {{"hz", 7'100'000}});
    CHECK(t.until([&] { return t.hz() == 7'100'000; }));
    t.display.listen("close");
    wait_for(t.loop, 300);
    CHECK_EQ(t.hz(), 7'100'000);
}

void the_big_knob() {
    Test t;
    t.settings.save(three);
    t.display.listen("stop_level", {{"level", "s7"}});
    t.world.talks = {{118'500'000, -60}};
    t.display.listen("start");
    CHECK(t.is("on_air"));
    t.radio.person_tunes(118'505'000);
    CHECK(t.is("listening"));
    CHECK(t.until([&] { return !t.borrowed(); }));
    CHECK_EQ(t.hz(), 118'505'000);
    t.display.listen("close");
    wait_for(t.loop, 300);
    CHECK_EQ(t.hz(), 118'505'000);

    // Stop is for the mode buttons and the talk button: it stays where it is.
    t.display.listen("open");
    t.display.listen("start");
    CHECK(t.is("on_air"));
    CHECK_EQ(t.display.listen("stop"), "");
    CHECK(t.until([&] { return !t.borrowed(); }));
    CHECK_EQ(t.hz(), 118'500'000);
}

void other_lists() {
    Test t;
    CHECK_EQ(t.display.listen("list", {{"name", "nonsense"}}), "There is no such list.");
    t.display.listen("list", {{"name", "this_band"}});
    json s = t.state();
    CHECK_EQ(s["list_name"], "20m voice");
    CHECK_EQ(s["step_hz"], 3000);
    CHECK_EQ(s["to_hz"], 14'350'000);
    // It goes along with the dial, and there it's the airband itself.
    t.radio.person_tunes(19'500'000);
    CHECK(t.until([&] { return t.state()["cannot_start"] == "no_band"; }));
    CHECK_EQ(t.display.listen("start"),
             "There's no band here. Tune to one, or press Scan for something else.");
    t.radio.person_tunes(121'500'000, "am");
    CHECK(t.until([&] { return t.state()["list"] == "airband"; }));
    CHECK_EQ(t.state()["total"], 760);

    // It begins where the dial is, and leaves the birdies out.
    t.stations.birdies = {{{"hz", 121'525'300}}};
    t.stations.me.changed("birdies");
    CHECK(t.until([&] { return t.state()["total"] == 759; }));
    const size_t before = t.radio.calls.size();
    t.display.listen("start");
    CHECK(t.until([&] { return t.radio.count("tune") >= 3; }));
    std::vector<int64_t> tuned;
    for (size_t i = before; i < t.radio.calls.size(); ++i)
        if (t.radio.calls[i].first == "tune") tuned.push_back(t.radio.calls[i].second["hz"]);
    CHECK((std::vector(tuned.begin(), tuned.begin() + 3) ==
           std::vector<int64_t>{121'500'000, 121'550'000, 121'575'000}));
    // Another list while it runs: it starts again with that one.
    t.display.listen("list", {{"name", "hf_aircraft"}, {"area", "asia"}});
    CHECK(t.until([&] { return t.hz() == 8'864'000; }));
    s = t.state();
    CHECK_EQ(s["list_name"], "HF aircraft, Asia");
    CHECK_EQ(s["state"], "looking");
    CHECK_EQ(s["total"], 2);
}

void while_it_sends() {
    Test t;
    t.settings.save(three);
    t.radio.set({{"sending", {{"id", 1}, {"why", "talk"}}}});
    CHECK(t.until([&] { return t.state()["cannot_start"] == "transmitting"; }));
    const std::string wait = "Wait until the radio has finished sending.";
    CHECK_EQ(t.display.listen("start"), wait);
    CHECK_EQ(t.display.listen("listen_to", {{"hz", 7'100'000}}), wait);
    CHECK_EQ(t.display.change("birdie_search", {{"on", true}}), wait);
    CHECK_EQ(t.display.listen("noise_measure"), wait);
    CHECK_EQ(t.display.listen("hunt", {{"band", "20m"}}), wait);
    CHECK_EQ(
        t.display.listen("watch_start", {{"rows", {{{"hz", 7'100'000}, {"mode", "lsb"}}}}, {"until", 0}}),
        wait);
    CHECK_EQ(t.radio.count("borrow"), 0);
    CHECK_EQ(t.radio.count("tune"), 0);
}

void the_chip_stops() {
    Test t;
    t.settings.save(three);
    t.display.listen("start");
    CHECK(t.is("looking"));
    t.radio.answers = false;
    CHECK(t.is("stopped"));
    CHECK_EQ(t.state()["cannot_start"], "no_readings");
    CHECK_EQ(t.state()["why"], "Stopped: the radio chip isn't answering.");
    CHECK(t.until([&] { return !t.borrowed(); }));
    CHECK_EQ(t.hz(), 14'200'000);
    t.radio.answers = true;
    CHECK_EQ(t.display.listen("start"), "");
    CHECK(t.is("looking"));
}

void radio_starts_again() {
    Test t;
    t.settings.save(three);
    t.display.listen("start");
    CHECK(t.until([&] { return t.hz() != 14'200'000; }));
    t.radio.stop();
    wait_for(t.loop, 100);
    CHECK_EQ(t.state()["state"], "stopped");
    CHECK_EQ(t.display.listen("start"), "The radio isn't ready yet.");
    t.radio.start();
    CHECK(t.until([&] { return t.display.listen("start").empty(); }));
    CHECK(t.until([&] { return t.borrowed() && t.hz() != 14'200'000; }));
    t.display.listen("close");
    CHECK(t.until([&] { return !t.borrowed() && t.hz() == 14'200'000; }));
}

// Display crashes: nobody has the app open any more.
void who_opened_it_goes() {
    Test t;
    t.settings.save(three);
    {
        Person web(t.loop, "Web");
        web.listen("start");
        CHECK(t.until([&] { return t.borrowed(); }));
    }
    CHECK(t.until([&] { return !t.borrowed() && t.hz() == 14'200'000; }));
    // One of two goes, and it runs on.
    auto web = std::make_unique<Person>(t.loop, "Web");
    web->listen("start");
    t.display.listen("open");
    web.reset();
    wait_for(t.loop, 300);
    CHECK(t.borrowed());
    t.display.listen("close");
    // Measuring and hunting are for whoever asked, whatever else is open.
    for (const bool hunt : {false, true}) {
        {
            Person other(t.loop, "Web");
            CHECK_EQ(hunt ? other.listen("hunt", {{"band", "40m"}}) : other.listen("noise_measure"), "");
            CHECK(t.until([&] { return t.borrowed(); }));
        }
        CHECK(t.until([&] { return !t.borrowed() && t.hz() == 14'200'000; }));
    }
}

void what_mcp_may() {
    Test t;
    t.settings.save(three);
    t.settings.kept = {{"level", "s9"}};
    t.world.talks = {{118'500'000, -60}};
    CHECK_EQ(t.mcp.listen("stop_level", {{"level", "s7"}}), "");
    CHECK_EQ(t.mcp.listen("start"), "");
    CHECK(t.is("on_air"));
    CHECK_EQ(t.radio.hold["touch"], "end");
    CHECK_EQ(t.radio.hold["no_sending"], true);
    // It can listen to one, and the person's own dial doesn't move for that.
    CHECK_EQ(t.mcp.listen("listen_to", {{"hz", 7'100'000}}), "");
    CHECK(t.until([&] { return t.hz() == 7'100'000; }));
    CHECK(t.borrowed());
    CHECK_EQ(t.radio.hold["no_sending"], true);
    CHECK_EQ(t.radio.own["hz"], 14'200'000);
    t.mcp.listen("close");
    CHECK(t.until([&] { return !t.borrowed() && t.hz() == 14'200'000; }));
    // Also when it listens to one straight away, without a scan before that.
    CHECK_EQ(t.mcp.listen("open"), "");
    CHECK_EQ(t.mcp.listen("listen_to", {{"hz", 7'100'000}}), "");
    CHECK(t.until([&] { return t.hz() == 7'100'000 && t.borrowed(); }));
    CHECK_EQ(t.radio.hold["no_sending"], true);
    CHECK_EQ(t.radio.hold["touch"], "end");
    t.mcp.listen("close");
    CHECK(t.until([&] { return !t.borrowed() && t.hz() == 14'200'000; }));
    // What it chose isn't what they find.
    wait_for(t.loop, 2300);
    CHECK_EQ(t.settings.kept, json({{"level", "s9"}}));

    // No Change, so no search for birdies and no deleting. D-Bus doesn't let it through that door either.
    // And a person who opens it has it.
    CHECK_EQ(t.mcp.listen("stop_level", {{"level", "s7"}}), "");
    CHECK_EQ(t.mcp.listen("start"), "");
    CHECK(t.is("on_air"));
    CHECK_EQ(t.display.listen("open"), "");
    CHECK(t.until([&] { return !t.borrowed(); }));
    const std::string no = "Someone is using this at the radio.";
    for (const char* action :
         {"open", "start", "stop", "skip", "carry_on", "noise_measure", "noise_stop", "hunt_mark"})
        CHECK_EQ(t.mcp.listen(action), no);
    CHECK_EQ(t.mcp.listen("watch_start", {{"rows", {{{"hz", 7'100'000}, {"mode", "lsb"}}}}, {"until", 0}}),
             no);
    CHECK_EQ(t.mcp.look("state")["state"], "stopped");
    // Nothing at all is on the Send door.
    for (const char* action : {"start", "listen_to", "birdie_search", "watch_start", "hunt"}) {
        CHECK(!t.mcp.ask(Door::send, action).empty());
        CHECK(!t.display.ask(Door::send, action).empty());
    }
}

void channels() {
    Test t;
    const auto channel = [&t](int n) { return t.display.look("cb")["channels"][static_cast<size_t>(n - 1)]; };
    // Opening it changes nothing.
    t.display.listen("list", {{"name", "cb"}});
    CHECK(t.until([&] { return t.state()["total"] == 40; }));
    wait_for(t.loop, 300);
    CHECK(!t.borrowed());
    CHECK_EQ(t.hz(), 14'200'000);
    CHECK_EQ(t.display.look("cb")["plan"], "europe");
    CHECK_EQ(t.display.look("cb")["last_channel"], 19);
    CHECK(channel(19)["dbm"].is_null());

    // To a channel: then the bars live, and the talk button works as everywhere.
    t.world.talks = {{27'145'000 + 10'000, -75}, {27'045'000, -70}};
    t.display.listen("listen_to", {{"hz", 27'145'000}});
    CHECK(t.until([&] { return t.hz() == 27'145'000 && t.borrowed(); }));
    CHECK_EQ(t.radio.state["mode"], "fm");
    CHECK_EQ(t.radio.hold["no_sending"], false);
    CHECK(!t.radio.quiet());
    CHECK(t.until([&] { return channel(20)["dbm"].is_number() && channel(20)["dbm"] > -95; }));
    CHECK(channel(25)["dbm"] < -105);
    CHECK_EQ(t.state()["state"], "listening");
    // The next one, and another mode, which stays.
    t.display.listen("listen_to", {{"hz", 27'155'000}});
    CHECK(t.until([&] { return t.hz() == 27'155'000; }));
    CHECK(t.until([&] { return t.borrowed(); }));
    t.radio.person_tunes(27'155'000, "usb");
    CHECK(t.until([&] { return t.state()["mode"] == "usb"; }));
    t.display.listen("listen_to", {{"hz", 27'165'000}});
    CHECK(t.until([&] { return t.hz() == 27'165'000; }));
    CHECK_EQ(t.radio.state["mode"], "usb");

    // The scan: it looks first, and listens only where something is.
    t.display.listen("stop_level", {{"level", "auto"}});
    CHECK_EQ(t.display.listen("start"), "");
    CHECK(t.is("on_air"));
    CHECK_EQ(t.radio.hold["no_sending"], true);
    CHECK_EQ(t.hz(), 27'045'000);  // the strongest of the two
    CHECK_EQ(t.state()["heard"][0]["name"], "CB 9");
    t.display.listen("skip");
    CHECK(t.until([&] { return t.state()["state"] == "on_air" && t.hz() == 27'155'000; }));
    CHECK(channel(9)["heard"].is_number());
    t.display.listen("ignore", {{"hz", 27'155'000}, {"on", true}});
    CHECK(t.until([&] { return t.state()["state"] == "on_air" && t.hz() == 27'045'000; }));
    CHECK_EQ(channel(20)["ignored"], true);

    // Leaving it on a channel: there they stay.
    t.display.listen("listen_to", {{"hz", 27'045'000}});
    CHECK(t.until([&] { return t.state()["state"] == "listening"; }));
    t.display.listen("close");
    CHECK(t.until([&] { return !t.borrowed(); }));
    CHECK_EQ(t.hz(), 27'045'000);
    CHECK_EQ(t.radio.own["hz"], 27'045'000);
    CHECK(
        t.until([&] { return t.settings.kept.is_object() && t.settings.kept.value("cb_channel", 0) == 9; }));
    CHECK_EQ(t.settings.kept["cb_modes"]["europe"], "usb");
    CHECK(!t.settings.kept.contains("list"));  // it's not on Scanner's button
}

void birdies() {
    Test t;
    t.world.talks = {{7'150'000, -90, true}, {1'850'000, -95, true}};
    t.stations.birdies = {{{"hz", 1}}};
    CHECK(t.display.look("birdie_search").is_null());
    CHECK_EQ(t.display.change("birdie_search", {{"on", true}}), "");
    CHECK(t.until([&] { return t.display.look("birdie_search").is_object() && t.borrowed(); }));
    CHECK(t.radio.quiet());
    CHECK_EQ(t.radio.hold["no_sending"], true);
    CHECK_EQ(t.radio.over["radio.zoom"], 1);
    CHECK_EQ(t.radio.over["radio.att"], false);
    CHECK_EQ(t.display.listen("start"), "The search for birdies is running. Stop it first.");
    CHECK_EQ(t.mcp.listen("start"), "Someone is using this at the radio.");
    CHECK(t.until([&] { return t.display.look("birdie_search")["found"] >= 1; }, 20'000));
    CHECK(t.display.look("birdie_search")["percent"] >= 1);
    // Stop keeps the ones from before.
    t.display.change("birdie_search", {{"on", false}});
    CHECK(t.display.look("birdie_search").is_null());
    CHECK(t.until([&] { return !t.borrowed() && t.hz() == 14'200'000; }));
    CHECK_EQ(t.stations.birdies, json({{{"hz", 1}}}));
    // The chip goes: it says so, and keeps them too.
    t.display.change("birdie_search", {{"on", true}});
    CHECK(t.until([&] { return t.borrowed(); }));
    t.radio.answers = false;
    CHECK(t.until([&] { return t.display.look("birdie_result").is_object(); }));
    CHECK_EQ(t.display.look("birdie_result")["words"], "Stopped: the radio chip isn't answering.");
    CHECK_EQ(t.stations.birdies, json({{{"hz", 1}}}));
}

// All of a search on a small part, as the real one takes minutes.
void the_end_of_a_search() {
    Test t;
    t.crash();
    Bus bus(t.loop);
    Settings settings(bus);
    Receiver receiver(bus, settings);
    BirdieFinder finder(bus, receiver, [] {});
    wait_for(t.loop, 200);
    const auto search = [&](int64_t to_hz) {
        finder.start({{"40m", 7'000'000, to_hz}});
        CHECK(t.until([&] { return !finder.running() && finder.result().is_object(); }, 20'000));
        CHECK(t.until([&] { return !t.borrowed() && t.hz() == 14'200'000; }));
        return finder.result()["words"].get<std::string>();
    };
    t.stations.birdies = {{{"hz", 1}}};
    t.world.talks = {{7'050'000, -90, true}, {7'400'000, -95, true}};
    CHECK_EQ(search(7'500'000), "2 found. Plug the antenna back in.");
    json found = t.stations.birdies;
    if (CHECK_EQ(found.size(), 2u))
        CHECK(std::abs(found[0]["hz"].get<int64_t>() - 7'050'000) < 500 && found[1]["hz"] > 7'399'000);
    // With the antenna still in it, everything there is looks like one. Nobody wants that list.
    t.world.talks.clear();
    for (int i = 0; i < 215; ++i) t.world.talks.push_back({7'004'000 + i * 5'510, -90, true});
    CHECK_EQ(search(8'200'000), "That's too many to be birdies. Was the antenna still plugged in?");
    CHECK_EQ(t.stations.birdies, found);
    t.world.talks.clear();
    CHECK_EQ(search(7'200'000), "None found. Plug the antenna back in.");
    CHECK_EQ(t.stations.birdies, json::array());
}

void hunting() {
    Test t;
    CHECK_EQ(t.display.listen("hunt"), "Choose a band from 160m to 10m.");  // nothing measured yet
    CHECK_EQ(t.display.listen("noise_keep"), "Measure first.");
    CHECK_EQ(t.display.listen("hunt_mark"), "Start the hunt first.");
    CHECK_EQ(t.display.listen("hunt_clear"), "There are no marks yet.");
    for (int i = 0; i < 10; ++i) t.world.talks.push_back({7'000'000 + i * 12'000, -80});
    CHECK_EQ(t.display.listen("hunt", {{"band", "40m"}}), "");
    CHECK(t.until([&] { return t.display.look("hunt")["state"] == "hunting" && t.borrowed(); }));
    json h = t.display.look("hunt");
    CHECK_EQ(t.radio.state["mode"], "am");
    CHECK(!t.radio.quiet());  // one hears it
    CHECK_EQ(t.radio.over["radio.pre"], false);
    CHECK(h["hz"] > 7'110'000 || t.world.meter(h["hz"]) < -110);  // none of the stations
    CHECK_EQ(h["higher"], "30m");
    CHECK(t.until([&] { return t.display.look("hunt")["dbm"].is_number(); }));
    CHECK_EQ(t.display.listen("hunt_mark"), "");
    CHECK_EQ(t.display.look("hunt")["marks"][0]["n"], 1);
    // The next band, and the knob.
    CHECK_EQ(t.display.listen("hunt", {{"band", "higher"}}), "");
    CHECK(t.until([&] { return t.display.look("hunt")["state"] == "hunting"; }));
    CHECK_EQ(t.display.look("hunt")["band"], "30m");
    wait_for(t.loop, 200);
    t.radio.person_tunes(10'120'000);
    CHECK(t.until([&] { return t.display.look("hunt")["hz"] == 10'120'000; }));
    // Close to it: the attenuator, once.
    t.world.talks = {{10'120'000, -40}};
    CHECK(t.until([&] { return t.radio.over["radio.att"] == true; }));
    CHECK_EQ(t.display.look("hunt")["att"], true);
    CHECK_EQ(t.display.listen("noise_stop"), "");
    CHECK(t.until([&] { return !t.borrowed(); }));
    CHECK_EQ(t.hz(), 14'200'000);
    CHECK_EQ(t.radio.over, json::object());
}

void measuring() {
    Test t;
    CHECK_EQ(t.display.listen("noise_measure"), "");
    CHECK(t.until([&] { return t.borrowed(); }));
    CHECK(t.radio.quiet());
    CHECK_EQ(t.display.look("noise")["state"], "measuring");
    CHECK(t.until([&] { return t.display.look("noise")["percent"] >= 5; }));
    // A scan takes its place, and everything is right again.
    t.settings.save(three);
    CHECK_EQ(t.display.listen("start"), "");
    CHECK_EQ(t.display.look("noise")["state"], "idle");
    CHECK(t.until([&] {
        return t.radio.state["borrowed"].is_object() && t.radio.state["borrowed"]["why"] == "Scanner";
    }));
    t.display.listen("close");
    CHECK(t.until([&] { return !t.borrowed() && t.hz() == 14'200'000; }));
}

// The whole of it takes half a minute with the real waits, so this is the one slow test.
void measured() {
    Test t;
    for (size_t i = 0; i < t.sound.sound.size(); ++i)
        t.sound.sound[i] = static_cast<int16_t>((rand() % 2000 - 1000) * (i % 240 < 24 ? 8 : 1));  // 100 Hz
    t.display.listen("noise_measure");
    CHECK(t.until([&] { return t.display.look("noise")["state"] == "idle"; }, 50'000));
    json n = t.display.look("noise");
    CHECK_EQ(n["stopped"], "");
    CHECK_EQ(n["bands"].size(), 10u);
    for (const json& b : n["bands"]) CHECK(b["dbm"] > -120 && b["dbm"] < -110 && b["before_dbm"].is_null());
    CHECK_EQ(t.sound.records.size(), 2u);
    CHECK_EQ(n["kind"], "mains");
    CHECK(n["measured"].is_number() && n["kept"].is_null());
    CHECK(!std::filesystem::exists(paths::data("watch/buzz")));
    CHECK(t.until([&] { return !t.borrowed() && t.hz() == 14'200'000; }));
    CHECK_EQ(t.display.listen("noise_keep"), "");
    n = t.display.look("noise");
    CHECK_EQ(n["bands"][3]["before_dbm"], n["bands"][3]["dbm"]);
    CHECK_EQ(n["kept"], n["measured"]);
    CHECK(t.until([&] { return t.settings.kept.is_object() && t.settings.kept.contains("noise"); }));
    // With a band measured, the hunt begins on the worst one.
    CHECK_EQ(t.display.listen("hunt"), "");
    CHECK_EQ(t.display.look("hunt")["band"], n["worst"]);
}

void a_watch() {
    Test t;
    const json rows{{{"hz", 7'100'000}, {"mode", "lsb"}, {"name", "Evening round"}},
                    {{"hz", 118'500'000}, {"mode", "am"}},
                    {{"hz", 7'100'000}, {"mode", "lsb"}}};  // the same again counts once
    const auto start = [&](Person& who, const json& some, int64_t until) {
        return who.listen("watch_start", {{"rows", some}, {"until", until}});
    };
    const int64_t now = std::time(nullptr);
    CHECK_EQ(start(t.display, json::array(), 0), "Add a frequency first.");
    CHECK_EQ(start(t.display, rows, now - 5), "Choose a time that is still to come.");
    CHECK_EQ(start(t.display, rows, now + 90'000), "A watch can last a day at most.");
    json many = json::array();
    for (int i = 0; i < 21; ++i) many.push_back({{"hz", 7'000'000 + i * 1000}, {"mode", "lsb"}});
    CHECK_EQ(start(t.display, many, 0), "A watch can have 20 frequencies.");
    CHECK_EQ(t.display.look("watches"), json::array());

    CHECK_EQ(start(t.display, rows, 0), "");
    const std::string id = t.display.value["id"];
    CHECK(t.until([&] { return t.hz() == 118'500'000; }));
    CHECK(t.radio.quiet());
    CHECK_EQ(t.radio.hold["no_sending"], true);
    CHECK_EQ(t.radio.hold["touch"], "share");  // one press mustn't cost the night
    CHECK_EQ(t.radio.state["borrowed"]["why"], "Watch");
    CHECK_EQ(t.display.look("watches")[0]["state"], "running");
    CHECK_EQ(t.display.look("watch", {{"id", id}})["rows"].size(), 2u);

    // Nothing gets in its way, and it goes on without anybody having an app open.
    const std::string no = "Watch is running. Stop it first.";
    CHECK_EQ(t.display.listen("start"), no);
    CHECK_EQ(t.display.listen("listen_to", {{"hz", 7'100'000}}), no);
    CHECK_EQ(t.display.listen("noise_measure"), no);
    CHECK_EQ(t.display.listen("hunt", {{"band", "20m"}}), no);
    CHECK_EQ(t.display.change("birdie_search", {{"on", true}}), no);
    CHECK_EQ(start(t.display, rows, 0), no);
    CHECK_EQ(t.display.change("watch_delete", {{"id", id}}), no);
    CHECK_EQ(t.mcp.listen("watch_stop", {{"id", id}}),
             "That watch was started at the radio, so only a person can stop it.");
    t.display.listen("open");
    t.display.listen("close");

    // Somebody is on air.
    wait_for(t.loop, 2500);
    t.world.talks = {{7'100'000, -60}};
    const auto marks = [&](size_t row) {
        return t.display.look("watch", {{"id", id}})["rows"][row]["marks"];
    };
    CHECK(t.until([&] { return marks(0).size() == 1; }));
    CHECK(t.until([&] { return t.sound.running; }));
    CHECK_EQ(t.sound.records[0]["watch"], id);
    CHECK_EQ(t.sound.records[0]["file"], "1.wav");
    CHECK_EQ(t.display.listen("watch_save", {{"id", id}, {"n", 1}}), "It's still being recorded.");

    // Radio crashes in the middle of it. Afterwards the night goes on.
    t.radio.stop();
    CHECK(t.until([&] { return !t.sound.running; }));
    t.world.talks.clear();
    wait_for(t.loop, 200);
    t.radio.start();
    CHECK(t.until([&] { return t.borrowed(); }, 9000));
    CHECK_EQ(t.radio.hold["no_sending"], true);
    wait_for(t.loop, 2500);
    t.world.talks = {{118'500'000, -60}};
    CHECK(t.until([&] { return marks(1).size() == 1; }));

    CHECK_EQ(t.display.listen("watch_stop", {{"id", id}}), "");
    CHECK(t.until([&] { return !t.borrowed() && t.hz() == 14'200'000; }));
    json w = t.display.look("watch", {{"id", id}});
    CHECK_EQ(w["state"], "stopped");
    CHECK_EQ(w["why"], "Stopped by you");
    CHECK_EQ(w["rows"][0]["times"], 1);
    CHECK_EQ(w["rows"][0]["name"], "Evening round");

    // What is saved goes to Recordings.
    CHECK_EQ(t.display.listen("watch_save", {{"id", id}, {"n", 1}}), "");
    CHECK(t.until([&] { return marks(0)[0]["saved"] == true; }));
    CHECK_EQ(t.sound.kept[0]["hz"], 7'100'000);
    CHECK_EQ(t.display.listen("watch_save", {{"id", id}, {"n", 9}}), "There is no recording of that.");
    CHECK_EQ(t.display.ask(Door::look, "watch", {{"id", "../.."}}), "That watch isn't there any more.");
    CHECK_EQ(t.display.change("watch_delete", {{"id", "../.."}}), "That watch isn't there any more.");
    CHECK_EQ(t.display.change("watch_delete", {{"id", id}, {"n", 1}}), "");
    CHECK_EQ(marks(0).size(), 0u);
    CHECK_EQ(t.display.change("watch_delete", {{"id", id}}), "");
    CHECK_EQ(t.display.look("watches"), json::array());
}

void how_a_watch_ends() {
    Test t;
    const json rows{{{"hz", 7'100'000}, {"mode", "lsb"}}};
    const auto last = [&] { return t.display.look("watches")[0]; };
    // At its time.
    t.display.listen("watch_start", {{"rows", rows}, {"until", std::time(nullptr) + 2}});
    CHECK(t.until([&] { return last()["state"] == "finished"; }));
    CHECK_EQ(last()["why"], "");
    CHECK(t.until([&] { return !t.borrowed() && t.hz() == 14'200'000; }));
    // By the battery. A number that can't be trusted yet says nothing, and neither does an empty one while
    // it's being charged.
    t.display.listen("watch_start", {{"rows", rows}, {"until", 0}});
    t.radio.power = {{"percent", 3}, {"plugged_in", false}, {"steady", false}};
    t.radio.me->changed("power", t.radio.power);
    wait_for(t.loop, 300);
    t.radio.power = {{"percent", 3}, {"plugged_in", true}, {"steady", true}};
    t.radio.me->changed("power", t.radio.power);
    wait_for(t.loop, 300);
    CHECK_EQ(last()["state"], "running");
    t.radio.power = {{"percent", 5}, {"plugged_in", false}, {"steady", true}};
    t.radio.me->changed("power", t.radio.power);
    CHECK(t.until([&] { return last()["state"] == "stopped"; }));
    CHECK_EQ(last()["why"], "Stopped: the battery was low");
    CHECK_EQ(t.display.listen("watch_start", {{"rows", rows}, {"until", 0}}),
             "The battery is low. Plug the radio in first.");
    t.radio.power["percent"] = 50;
    t.radio.me->changed("power", t.radio.power);
    wait_for(t.loop, 100);
    // By MCP, when it's its own.
    t.mcp.listen("watch_start", {{"rows", rows}, {"until", 0}});
    CHECK_EQ(t.mcp.listen("watch_stop", {{"id", t.mcp.value["id"]}}), "");
    CHECK_EQ(last()["why"], "Stopped by MCP");
    // By a hand on the knob that Display didn't ask about.
    CHECK_EQ(t.display.listen("watch_start", {{"rows", rows}, {"until", 0}}), "");
    CHECK(t.until([&] { return t.hz() == 7'100'000; }));
    wait_for(t.loop, 100);
    t.radio.person_tunes(7'150'000);
    CHECK(t.until([&] { return last()["state"] == "stopped"; }));
    // By a crash of this service. Whatever was on the card is there, and it doesn't start again by itself.
    // The radio is still being given back when this one starts.
    CHECK_EQ(t.display.listen("watch_start", {{"rows", rows}, {"until", 0}}), "");
    CHECK(t.until([&] { return t.borrowed(); }));
    t.crash();
    wait_for(t.loop, 100);
    t.bus = std::make_unique<Bus>(t.loop);
    t.radio.do_it("give_back", {{"stay", false}}, {t.radio.by, ""});  // as Radio does when a borrower is gone
    t.scanner = std::make_unique<Scanner>(*t.bus);
    wait_for(t.loop, 300);
    CHECK_EQ(last()["state"], "stopped");
    CHECK_EQ(last()["why"], "Stopped: the radio was switched off");
    CHECK(!t.borrowed());
    CHECK_EQ(t.display.look("watches").size(), 5u);
}

void somebody_else_has_it() {
    Test t;
    t.settings.save(three);
    t.radio.by = ":9.9";
    t.radio.set({{"borrowed", {{"by", "digital"}, {"why", "FT8"}}}});
    wait_for(t.loop, 100);
    const std::string no = "Something else is using the radio.";
    CHECK_EQ(t.display.listen("start"), no);
    CHECK_EQ(t.display.listen("noise_measure"), no);
    CHECK_EQ(
        t.display.listen("watch_start", {{"rows", {{{"hz", 7'100'000}, {"mode", "lsb"}}}}, {"until", 0}}),
        no);
    CHECK_EQ(t.display.look("watches"), json::array());
    CHECK_EQ(t.radio.count("tune"), 0);
}

// As long as it isn't known what was kept, writing would take that away.
void what_was_kept() {
    Test t;
    t.crash();
    const json before{{"level", "s9"}, {"noise", {{"at", 1}, {"bands", {{"40m", -100}}}}}};
    t.settings.kept = before;
    t.settings.wont_say = true;
    t.bus = std::make_unique<Bus>(t.loop);
    t.scanner = std::make_unique<Scanner>(*t.bus);
    wait_for(t.loop, 200);
    CHECK_EQ(t.display.listen("stop_level", {{"level", "s7"}}), "");
    wait_for(t.loop, 3500);
    CHECK_EQ(t.settings.kept, before);
}

void strange_questions() {
    Test t;
    const std::vector<json> strange{nullptr,
                                    5,
                                    "x",
                                    json::array(),
                                    {{"hz", "x"}},
                                    {{"hz", -1}, {"on", true}},
                                    {{"hz", 9e300}, {"on", 5}},
                                    {{"name", 5}},
                                    {{"name", "cb"}, {"plan", 5}},
                                    {{"s", 3}},
                                    {{"level", "s99"}},
                                    {{"id", 5}, {"n", "x"}},
                                    {{"id", ".."}, {"n", 1}},
                                    {{"rows", 5}},
                                    {{"rows", {5}}},
                                    {{"rows", {{{"hz", 7'100'000}, {"mode", 5}}}}},
                                    {{"rows", {{{"hz", 7'100'000}, {"mode", "nonsense"}}}}, {"until", 0}},
                                    {{"rows", {{{"hz", -7}, {"mode", "lsb"}}}}, {"until", 0}},
                                    {{"rows", {{{"hz", 7'100'000}, {"mode", "lsb"}}}}, {"until", "x"}},
                                    {{"band", std::string(100'000, 'x')}}};
    for (const json& a : strange) {
        for (const char* what :
             {"state", "cb", "birdie_search", "birdie_result", "noise", "hunt", "watches", "watch"})
            t.display.ask(Door::look, what, a);
        for (const char* what : {"list", "listen_to", "ignore", "stop_level", "wait", "hunt", "watch_start",
                                 "watch_stop", "watch_save"})
            t.mcp.listen(what, a);
        for (const char* what : {"birdie_search", "watch_delete"}) t.display.change(what, a);
    }
    CHECK_EQ(t.state()["state"].is_string(), true);
    CHECK_EQ(t.display.look("watches"), json::array());
}
}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::pair<std::string, void (*)()>> all{{"a_scan", a_scan},
                                                              {"listen_to_one", listen_to_one},
                                                              {"the_big_knob", the_big_knob},
                                                              {"other_lists", other_lists},
                                                              {"while_it_sends", while_it_sends},
                                                              {"the_chip_stops", the_chip_stops},
                                                              {"radio_starts_again", radio_starts_again},
                                                              {"who_opened_it_goes", who_opened_it_goes},
                                                              {"what_mcp_may", what_mcp_may},
                                                              {"channels", channels},
                                                              {"birdies", birdies},
                                                              {"hunting", hunting},
                                                              {"measuring", measuring},
                                                              {"measured", measured},
                                                              {"a_watch", a_watch},
                                                              {"how_a_watch_ends", how_a_watch_ends},
                                                              {"somebody_else_has_it", somebody_else_has_it},
                                                              {"strange_questions", strange_questions},
                                                              {"the_end_of_a_search", the_end_of_a_search},
                                                              {"what_was_kept", what_was_kept}};
    for (const auto& [name, test] : all)
        if (argc < 2 || name == argv[1]) test();
    return checks_failed();
}
