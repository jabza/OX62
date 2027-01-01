// Wi-Fi, the hotspot, the cable, the addresses and the radio's name, on a NetworkManager of our own.
#include "../network.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "../files.hpp"
#include "check.hpp"
#include "fake_network.hpp"
#include "radio.hpp"

using namespace ox;
using namespace ox::system;

namespace {
struct World {
    Loop loop;
    Bus theirs{loop}, ours{loop};
    FakeRadio radio;
    FakeNetworkManager nm{theirs};
    Settings settings{ours};
    Client keeper{ours, "Settings"};
    Kept kept;
    Screen screen{ours};
    Network network;

    explicit World(const json& start = json::object(), CableTimes cable = {Millis(150), Millis(100)})
        : radio(theirs, start),
          network(
              ours, settings, keeper, kept, screen, [](const std::string&) {},
              {Millis(500), Millis(1500), Millis(100), Millis(1000), Millis(400)}, cable) {
        nm.add_wifi("wlan0");
        nm.set_routers({{"Home Wi-Fi", "correct horse", 80},
                        {"Garden", "correct horse", 40},
                        {"Cafe", "", 20},
                        {"Office", "x", 70, Router::enterprise}});
        CHECK(until(loop, [&] { return network.wifi_list().size() == 4 && !radio.secrets.empty(); }));
    }

    json row(const std::string& name) {
        for (const auto& r : network.wifi_list())
            if (r["name"] == name) return r;
        return json::object();
    }
    std::string words() const {
        const json result = network.status()["result"];
        return result.is_null() ? "" : result["words"].get<std::string>();
    }
    std::string join(const std::string& name, const std::string& password, bool hidden = false) {
        try {
            network.join({{"name", name}, {"password", password}, {"hidden", hidden}});
        } catch (const Refused& e) {
            return e.what();
        }
        CHECK(until(loop, [&] { return !network.status()["result"].is_null(); }));
        wait(loop, Millis(60));
        return words();
    }
    size_t tries(const std::string& name) const { return std::ranges::count(nm.log, "join " + name); }
};

void joining() {
    World w;
    CHECK_EQ(w.network.status()["state"].get<std::string>(), "not_joined");
    CHECK_EQ(w.row("Home Wi-Fi")["bars"].get<int>(), 4);
    CHECK(w.row("Home Wi-Fi")["locked"] == true && w.row("Cafe")["locked"] == false);
    CHECK(w.row("Office")["can_join"] == false);

    CHECK_EQ(w.join("Home Wi-Fi", "correct horse"), "Joined Home Wi-Fi.");
    CHECK_EQ(w.nm.joined(), "Home Wi-Fi");
    CHECK(w.radio.told("Joined Home Wi-Fi."));
    CHECK(w.nm.on_card.begin()->second);
    const json now = w.network.status();
    CHECK_EQ(now["state"].get<std::string>(), "joined");
    CHECK_EQ(now["name"].get<std::string>(), "Home Wi-Fi");
    CHECK_EQ(now["address"].get<std::string>(), "192.168.1.50");
    CHECK_EQ(w.network.wifi_list()[0]["name"].get<std::string>(), "Home Wi-Fi");
    CHECK(w.row("Home Wi-Fi")["joined"] == true && w.row("Home Wi-Fi")["saved"] == true);

    CHECK_EQ(w.join("Cafe", ""), "Joined Cafe.");
    CHECK_EQ(w.nm.joined(), "Cafe");
    // Back to one that is saved needs no password.
    CHECK_EQ(w.join("Home Wi-Fi", ""), "Joined Home Wi-Fi.");
    CHECK_EQ(w.nm.profiles(), 2u);

    w.network.forget("Home Wi-Fi");
    CHECK(until(w.loop, [&] { return w.nm.profiles() == 1 && w.row("Home Wi-Fi")["saved"] == false; }));
    try {
        w.network.forget("Home Wi-Fi");
        CHECK(false);
    } catch (const Refused&) {
    }
}

void refusing() {
    World w;
    CHECK_EQ(w.join("Home Wi-Fi", "short"), "A Wi-Fi password has at least 8 letters.");
    CHECK_EQ(w.join("Home Wi-Fi", ""), "That network needs a password.");
    CHECK_EQ(w.join("Home Wi-Fi", std::string(64, 'z')), "A Wi-Fi password has at most 63 letters.");
    CHECK_EQ(w.join("Nowhere", "correct horse"), "That network isn't in range.");
    CHECK_EQ(w.join("Office", "correct horse"),
             "The radio can't join this kind of network. It needs one with a password only.");
    CHECK_EQ(w.nm.log.size(), 0u);  // none of it reached NetworkManager

    // Three tries, and a wrong password isn't kept.
    CHECK_EQ(w.join("Home Wi-Fi", "wrong password"), "Couldn't join. Check the password, or move closer.");
    CHECK_EQ(w.tries("Home Wi-Fi"), 3u);
    CHECK_EQ(w.nm.profiles(), 0u);
}

void difficult_routers() {
    World w;
    w.nm.set_routers({{"Silent", "correct horse", 80, Router::silent},
                      {"No address", "correct horse", 80, Router::no_address},
                      {"Shaky", "correct horse", 80, Router::works, false, false, false, 2},
                      {"New", "correct horse", 80, Router::works, true},
                      {"Hidden", "correct horse", 80, Router::works, false, false, true}});
    CHECK(until(w.loop, [&] { return !w.row("Shaky").empty(); }));
    CHECK_EQ(w.join("Silent", "correct horse"), "The router didn't answer. Move closer and try again.");
    CHECK_EQ(w.tries("Silent"), 3u);
    CHECK_EQ(w.join("No address", "correct horse"), "Joined, but the router gave no address.");
    CHECK_EQ(w.join("Shaky", "correct horse"), "Joined Shaky.");
    CHECK_EQ(w.tries("Shaky"), 3u);
    CHECK_EQ(w.join("New", "correct horse"), "Joined New.");
    CHECK_EQ(Networks::text(w.nm.profile("New"), "802-11-wireless-security", "key-mgmt"), "sae");
    CHECK_EQ(w.join("Hidden", "correct horse"), "That network isn't in range.");
    CHECK_EQ(w.join("Hidden", "correct horse", true), "Joined Hidden.");
}

// The password changed at the router: joining with the new one replaces the old one.
void new_password() {
    World w;
    CHECK_EQ(w.join("Garden", "correct horse"), "Joined Garden.");
    w.nm.set_routers({{"Garden", "battery staple", 80}});
    wait(w.loop, Millis(60));
    CHECK_EQ(w.join("Garden", "not this one"), "Couldn't join. Check the password, or move closer.");
    CHECK_EQ(Networks::text(w.nm.profile("Garden"), "802-11-wireless-security", "psk"), "correct horse");
    CHECK_EQ(w.join("Garden", "battery staple"), "Joined Garden.");
    CHECK_EQ(w.nm.profiles(), 1u);
    CHECK_EQ(Networks::text(w.nm.profile("Garden"), "802-11-wireless-security", "psk"), "battery staple");
}

void router_button() {
    World w;
    w.network.press_button();
    CHECK_EQ(w.network.status()["job"]["what"].get<std::string>(), "button");
    wait(w.loop, Millis(250));
    CHECK(std::ranges::count(w.nm.log, "scan") >= 2);
    CHECK_EQ(w.tries("Garden"), 0u);
    w.nm.press("Garden");
    CHECK(until(w.loop, [&] { return !w.words().empty(); }));
    CHECK_EQ(w.words(), "Joined Garden.");
    CHECK_EQ(std::ranges::count(w.nm.log, "agent answered"), 0);
    CHECK(until(w.loop, [&] {
        const json p = w.nm.profile("Garden");
        return Networks::text(p, "802-11-wireless-security", "wps-method") == "1";
    }));
    CHECK_EQ(Networks::text(w.nm.profile("Garden"), "802-11-wireless-security", "psk"), "correct horse");
    CHECK(until(w.loop, [&] { return w.nm.log.back() == "no agent"; }));
}

void router_button_goes_wrong() {
    World w;
    w.network.press_button();
    CHECK(until(w.loop, [&] { return !w.words().empty(); }));
    CHECK_EQ(w.words(), "The router didn't answer. Join with the password instead.");

    // Two at once: one of them may be a stranger's.
    w.network.press_button();
    w.nm.press("Garden");
    w.nm.press("Home Wi-Fi");
    CHECK(until(w.loop, [&] { return !w.words().empty(); }));
    CHECK_EQ(w.words(), "Two routers answered. Wait 2 minutes, or join with the password.");
    CHECK_EQ(w.nm.profiles(), 0u);
}

// The news of the second may come a moment after the first.
void two_buttons_one_after_the_other() {
    World w;
    w.network.press_button();
    w.nm.press("Garden");
    wait(w.loop, Millis(80));
    w.nm.press("Home Wi-Fi");
    CHECK(until(w.loop, [&] { return !w.words().empty(); }));
    CHECK_EQ(w.words(), "Two routers answered. Wait 2 minutes, or join with the password.");
    CHECK_EQ(w.nm.profiles(), 0u);
}

void stopping() {
    World w;
    w.nm.set_routers({{"Silent", "correct horse", 80, Router::silent}});
    CHECK(until(w.loop, [&] { return !w.row("Silent").empty(); }));
    w.network.join({{"name", "Silent"}, {"password", "correct horse"}});
    CHECK(until(w.loop, [&] { return w.nm.profiles() == 1; }));
    wait(w.loop, Millis(50));
    w.network.stop();
    wait(w.loop, Millis(300));
    CHECK_EQ(w.nm.profiles(), 0u);
    CHECK_EQ(w.tries("Silent"), 1u);
    CHECK(w.network.status()["job"].is_null() && w.words().empty());

    // Before NetworkManager could even say what it made of it.
    w.network.join({{"name", "Silent"}, {"password", "correct horse"}});
    w.network.stop();
    CHECK(until(w.loop, [&] { return w.tries("Silent") == 2; }));
    CHECK(until(w.loop, [&] { return w.nm.profiles() == 0; }));
}

void too_busy_at_first() {
    Loop loop;
    Bus theirs(loop), ours(loop);
    FakeNetworkManager nm(theirs);
    nm.add_wifi("wlan0");
    nm.fake.too_busy = 1;
    int changes = 0;
    Mirror mirror(ours, nm::manager, "/org/freedesktop", [&] { ++changes; });
    CHECK(until(loop, [&] { return changes > 0; }, Millis(5000)));
    CHECK(nm.fake.too_busy == 0 && !mirror.all(nm::device).empty());
}

void hotspot() {
    World w({{"hotspot.name", "Shack; 1"}, {"wifi.on", false}});
    CHECK(until(w.loop, [&] { return w.nm.fake.value(nm::root, nm::manager, "WirelessEnabled") == false; }));
    try {
        w.network.join({{"name", "Garden"}, {"password", "correct horse"}});
        CHECK(false);
    } catch (const Refused& e) {
        CHECK_EQ(std::string(e.what()), "Turn Wi-Fi on first.");
    }
    const std::string password = w.radio.secrets["hotspot.password"];
    CHECK(password.size() >= 8);

    w.network.hotspot(true);
    CHECK(until(w.loop, [&] { return w.network.status()["state"] == "hotspot"; }));
    json p = w.nm.profile("Shack; 1");
    CHECK_EQ(Networks::text(p, "802-11-wireless", "mode"), "ap");
    CHECK_EQ(Networks::text(p, "802-11-wireless-security", "psk"), password);
    CHECK(!w.nm.on_card.begin()->second);
    CHECK_EQ(w.network.hotspot_details()["square_code"].get<std::string>(),
             "WIFI:T:WPA;S:Shack\\; 1;P:" + password + ";;");
    CHECK(w.network.wifi_list().empty() || w.row("Shack; 1").empty());

    // With a new password it starts again.
    w.radio.secrets["hotspot.password"] = "another one";
    w.radio.settings_service.changed("secrets");
    CHECK(until(w.loop, [&] {
        return Networks::text(w.nm.profile("Shack; 1"), "802-11-wireless-security", "psk") == "another one" ||
               w.nm.profiles() == 2;
    }));

    CHECK(until(w.loop, [&] { return w.network.status()["state"] == "hotspot"; }));
    w.network.hotspot(false);
    CHECK(until(w.loop, [&] { return w.nm.fake.value(nm::root, nm::manager, "WirelessEnabled") == false; }));
    CHECK_EQ(w.network.status()["state"].get<std::string>(), "off");
}

void hotspot_that_goes_by_itself() {
    World w;
    Remote nm(w.ours, "org.freedesktop.NetworkManager");
    const auto it_stops = [&](const char* number) {
        nm.call(nm::root, nm::manager, "DeactivateConnection", "o",
                json::array({nm::root + "/ActiveConnection/" + number}));
        return until(w.loop, [&] { return w.network.status()["hotspot"] == false; });
    };
    w.network.hotspot(true);
    CHECK(until(w.loop, [&] { return w.network.status()["state"] == "hotspot"; }));
    CHECK(it_stops("1"));
    CHECK(until(w.loop, [&] { return w.radio.told("The hotspot has stopped. Turn it on again."); }));
    w.radio.tells.clear();
    w.network.hotspot(true);
    CHECK(until(w.loop, [&] { return w.network.status()["state"] == "hotspot"; }));
    w.network.hotspot(false);  // and when somebody turns it off there's nothing to say
    CHECK(until(w.loop, [&] { return w.network.status()["hotspot"] == false; }));
    wait(w.loop, Millis(200));
    CHECK(w.radio.tells.empty());
}

void hotspot_that_does_not_start() {
    World w({{"wifi.on", false}});
    CHECK(until(w.loop, [&] { return w.nm.fake.value(nm::root, nm::manager, "WirelessEnabled") == false; }));
    w.nm.fake.method(nm::manager, "AddAndActivateConnection2", "",
                     [](const std::string&, const json&) -> json {
                         throw FakeError(nm::manager + ".UnknownDevice", "No access point mode");
                     });
    w.network.hotspot(true);
    CHECK(w.network.status()["hotspot"] == true);
    CHECK(until(w.loop, [&] { return w.radio.told("The hotspot couldn't start."); }));
    CHECK(until(w.loop, [&] { return w.network.status()["hotspot"] == false; }));
    CHECK(until(w.loop, [&] { return w.nm.fake.value(nm::root, nm::manager, "WirelessEnabled") == false; }));
}

void addresses() {
    World w;
    w.nm.save_profile({{"connection", {{"type", variant("s", "802-3-ethernet")}}}});
    CHECK_EQ(w.join("Garden", "correct horse"), "Joined Garden.");
    // No public address, on Wi-Fi or on the cable, whose profile NetworkManager made by itself.
    for (const char* which : {"Garden", ""})
        CHECK(until(w.loop,
                    [&] { return Networks::text(w.nm.profile(which), "ipv6", "method") == "link-local"; }));
    w.radio.set({{"network.wifi_address", "hand"},
                 {"network.ip", "192.168.1.77"},
                 {"network.gateway", "192.168.1.1"}});
    CHECK(until(w.loop, [&] { return w.nm.profile("Garden")["ipv4"]["method"][1] == "manual"; }));
    json ipv4 = w.nm.profile("Garden")["ipv4"];
    CHECK_EQ(ipv4["address-data"][1][0].dump(),
             json({{"address", variant("s", "192.168.1.77")}, {"prefix", variant("u", 24)}}).dump());
    CHECK_EQ(ipv4["dns-data"][1].dump(), "[\"192.168.1.1\"]");
    CHECK(until(w.loop, [&] { return w.nm.log.back() == "reapply"; }));
    CHECK(!w.nm.profile("")["ipv4"].is_object() ||
          w.nm.profile("")["ipv4"]["method"][1] == "auto");  // the cable's
    CHECK_EQ(Networks::text(w.nm.profile("Garden"), "802-11-wireless-security", "psk"), "correct horse");

    for (const char* now : {"auto", "manual", "auto"}) {  // and the same address once more
        w.radio.set({{"network.wifi_address", now == std::string("auto") ? "auto" : "hand"}});
        CHECK(until(w.loop, [&] { return w.nm.profile("Garden")["ipv4"]["method"][1] == now; }));
    }

    for (const char* bad :
         {"", "300.1.1.1", "192.168.1", "192.168.1.5/0", "192.168.1.5/33", "0.0.0.0", "hello"})
        CHECK_EQ(ipv4_settings({bad, "", ""}).dump(), automatic_ipv4().dump());
}

void adapters() {
    // A chip of the radio's own, and another one in the USB socket.
    const auto usb = [](const std::string& name, const std::string& vendor, const std::string& product,
                        const std::string& label) {
        const std::filesystem::path device = place("/sys/devices/usb/" + name);
        std::filesystem::create_directories(device / "part");
        std::filesystem::create_directories(place("/sys/class/net/" + name));
        std::filesystem::create_directory_symlink(device / "part",
                                                  place("/sys/class/net/" + name + "/device"));
        std::ofstream(device / "idVendor") << vendor << "\n";
        std::ofstream(device / "idProduct") << product << "\n";
        std::ofstream(device / "product") << label << "\n";
    };
    usb("wlan0", "0bda", "d723", "802.11n WLAN Adapter");
    usb("wlan1", "2357", "010c", "TL-WN722N");
    World w;
    w.nm.add_wifi("wlan1");
    CHECK(until(w.loop, [&] { return w.network.status()["adapters"].size() == 2; }));
    CHECK_EQ(w.network.status()["adapters"][1].dump(), R"({"label":"TL-WN722N","value":"2357:010c"})");
    const auto managed = [&](const std::string& name) {
        return w.nm.fake.value(nm::root + "/Devices/" + name, nm::device, "Managed") == true;
    };
    CHECK(until(w.loop, [&] { return managed("wlan0") && !managed("wlan1"); }));
    w.radio.set({{"wifi.adapter", "2357:010c"}});
    CHECK(until(w.loop, [&] { return !managed("wlan0") && managed("wlan1"); }));
    // Unplugged: the built-in one takes over.
    w.nm.fake.remove(nm::root + "/Devices/wlan1");
    CHECK(until(w.loop, [&] { return managed("wlan0"); }));
}

void name_cable_and_country() {
    std::filesystem::create_directories(place("/proc/sys/kernel"));
    std::ofstream(place("/proc/sys/kernel/hostname")) << "x6200\n";
    World w;
    Bus other(w.loop);
    Fake supplicant(other, "fi.w1.wpa_supplicant1", "/none");
    supplicant.method("fi.w1.wpa_supplicant1", "GetInterface", "o", [](const std::string&, const json& a) {
        CHECK_EQ(a.at(0).get<std::string>(), "wlan0");
        return json::array({"/interface/3"});
    });
    const auto country = [&] {
        return supplicant.value("/interface/3", "fi.w1.wpa_supplicant1.Interface", "Country");
    };
    w.network.set_country_here("GB");
    CHECK(until(w.loop, [&] { return country() == "GB"; }));
    w.radio.set({{"wifi.country", "CH"}});
    CHECK(until(w.loop, [&] { return country() == "CH"; }));

    w.radio.set({{"network.name", "shack"}});
    CHECK(until(w.loop, [&] { return read_line(place("/proc/sys/kernel/hostname")) == "shack"; }));
    w.radio.set({{"network.name", "../etc"}});
    wait(w.loop, Millis(50));
    CHECK_EQ(w.network.status()["radio_name"].get<std::string>(), "shack");

    w.nm.add_cable();
    CHECK(until(w.loop, [&] { return w.network.status()["cable"] == true; }));
    CHECK_EQ(w.network.status()["cable_address"].get<std::string>(), "192.168.1.60");
}

void cable() {
    World w;
    const auto state = [&](const std::string& name) {
        const bool so = until(w.loop, [&] { return w.network.status()["cable_state"] == name; });
        wait(w.loop, Millis(50));  // for what follows from it
        return so;
    };
    const auto messages = [&](const char* text) { return std::ranges::count(w.radio.tells, text); };
    const char *good = "Connected by cable.", *lonely = "The cable works, but there's no internet on it.";
    CHECK(state("none"));
    CHECK_EQ(w.network.status()["internet"].get<std::string>(), "");
    w.nm.set_way_out("802-11-wireless");
    CHECK(until(w.loop, [&] { return w.network.status()["internet"] == "wifi"; }));

    // A Morse interface with a network of its own, which NetworkManager is told to leave alone.
    w.nm.set_cable(10, 0, "smartcw");
    wait(w.loop, Millis(150));  // and from here on a message may come
    CHECK_EQ(w.network.status()["cable_state"].get<std::string>(), "none");

    w.nm.set_cable(20);
    CHECK(state("unplugged"));
    CHECK(w.network.status()["cable"] == false);
    w.nm.set_cable(70);
    CHECK(state("connecting"));
    w.nm.set_cable(nm::joined);
    CHECK(until(w.loop, [&] { return w.network.status()["cable"] == true; }));
    CHECK_EQ(w.network.status()["cable_state"].get<std::string>(), "connecting");
    w.nm.set_cable(nm::joined, 4);
    w.nm.set_way_out("802-3-ethernet");
    CHECK(state("connected"));
    CHECK(until(w.loop, [&] { return w.network.status()["internet"] == "cable" && messages(good) == 1; }));
    // The router loses its line later on: Wi-Fi takes over, and nobody has to be told.
    w.nm.set_cable(nm::joined, 3);
    CHECK(state("no_internet"));
    w.nm.set_cable(nm::joined, 4);
    CHECK(state("connected"));

    // Now into a computer, which has no internet to give.
    w.nm.set_cable(20);
    CHECK(state("unplugged"));
    w.nm.set_cable(nm::joined, 3);
    w.nm.set_way_out("802-11-wireless");
    CHECK(state("no_internet"));
    CHECK(until(w.loop, [&] { return messages(lonely) == 1; }));
    CHECK_EQ(w.network.status()["cable_address"].get<std::string>(), "192.168.1.60");
    // A second adapter that does lead to the internet is the one that counts.
    w.nm.set_cable(nm::joined, 4, "eth1");
    CHECK(state("connected"));
    wait(w.loop, Millis(200));
    CHECK_EQ(messages(good), 1);
    CHECK_EQ(messages(lonely), 1);
}

void cable_from_the_start() {
    World w(json::object(), {Millis(150), Millis(60'000)});
    w.nm.set_cable(20);
    w.nm.set_cable(nm::joined, 4);
    CHECK(until(w.loop, [&] { return w.network.status()["cable_state"] == "connected"; }));
    wait(w.loop, Millis(200));
    CHECK(w.radio.tells.empty());
}

void one_address_by_hand() {
    World w({{"network.wifi_address", "hand"}, {"network.ip", "192.168.1.77"}});
    w.radio.set({{"network.cable_address", "hand"}});
    CHECK(until(w.loop, [&] { return w.radio.settings["network.wifi_address"] == "auto"; }));
    CHECK_EQ(w.radio.settings["network.cable_address"].get<std::string>(), "hand");
    w.radio.set({{"network.wifi_address", "hand"}});
    CHECK(until(w.loop, [&] { return w.radio.settings["network.cable_address"] == "auto"; }));
    CHECK_EQ(w.radio.settings["network.wifi_address"].get<std::string>(), "hand");
}

void names_that_are_not_text() {
    World w;
    w.nm.set_routers({{"Caf\xe9", "correct horse", 80}});
    CHECK(until(w.loop, [&] { return w.network.wifi_list().size() == 1; }));
    const std::string name = w.network.wifi_list()[0]["name"];
    CHECK_EQ(name, "Caf\xef\xbf\xbd");
    CHECK_EQ(w.join(name, "correct horse"), "Joined " + name + ".");
    CHECK_EQ(w.nm.joined(), "Caf\xe9");
}

void nothing_there() {
    Loop loop;
    Bus theirs(loop), ours(loop);
    FakeRadio radio(theirs, json::object());
    Settings settings(ours);
    Client keeper(ours, "Settings");
    Kept kept;
    Screen screen(ours);
    Network network(ours, settings, keeper, kept, screen, [](const std::string&) {});
    wait(loop, Millis(50));
    CHECK_EQ(network.status()["state"].get<std::string>(), "missing");
    network.scan();
    try {
        network.join({{"name", "Garden"}, {"password", "correct horse"}});
        CHECK(false);
    } catch (const Refused& e) {
        CHECK_EQ(std::string(e.what()), "This radio's Wi-Fi isn't working.");
    }
}
}  // namespace

int main() {
    new_root();
    joining();
    refusing();
    difficult_routers();
    new_password();
    router_button();
    router_button_goes_wrong();
    two_buttons_one_after_the_other();
    stopping();
    too_busy_at_first();
    hotspot();
    hotspot_that_does_not_start();
    hotspot_that_goes_by_itself();
    addresses();
    new_root();
    adapters();
    new_root();
    name_cable_and_country();
    cable();
    cable_from_the_start();
    one_address_by_hand();
    names_that_are_not_text();
    nothing_there();
    return checks_failed();
}
