// Headphones and keyboards, on a BlueZ of our own.
#include "../bluetooth.hpp"

#include <algorithm>

#include "check.hpp"
#include "fake_others.hpp"
#include "radio.hpp"

using namespace ox;
using namespace ox::system;

namespace {
constexpr const char* headphones = "00:11:22:33:44:55";
constexpr const char* keyboard = "00:11:22:33:44:66";

struct World {
    Loop loop;
    Bus theirs{loop}, ours{loop};
    FakeRadio radio;
    FakeSystemd systemd{theirs};
    FakeBlueZ bluez{theirs,
                    {{headphones, "Headphones", "audio-headset"},
                     {keyboard, "Keyboard", "input-keyboard", true, "passkey"},
                     {"00:11:22:33:44:77", "Phone", "phone"},
                     {"00:11:22:33:44:88", "Dead", "audio-headphones", false}}};
    Settings settings{ours};
    Units units{ours};
    Screen screen{ours};
    Bluetooth bluetooth;

    explicit World(const json& start = {{"bluetooth.on", true}})
        : radio(theirs, start),
          bluetooth(ours, settings, units, screen, [] {}, {Millis(300), Millis(1000), Millis(700)}) {}

    void ready() {
        bluez.add_adapter("hci0");
        CHECK(until(loop, [&] { return !bluez.agent.empty(); }));
    }
    void find() {
        bluetooth.find();
        CHECK(until(loop, [&] { return bluetooth.status()["found"].size() == 3; }));
    }
    std::string pair(const char* address) {
        bluetooth.pair(address);
        CHECK(until(loop, [&] { return !bluetooth.status()["result"].is_null(); }));
        wait(loop, Millis(60));
        return bluetooth.status()["result"]["words"];
    }
};

std::string refusal(const std::function<void()>& fn) {
    try {
        fn();
    } catch (const Refused& e) {
        return e.what();
    }
    return "";
}

void switching() {
    World w({{"bluetooth.on", false}});
    wait(w.loop, Millis(50));
    CHECK_EQ(w.bluetooth.status()["state"].get<std::string>(), "off");
    CHECK_EQ(refusal([&] { w.bluetooth.find(); }), "Turn Bluetooth on first.");
    CHECK_EQ(w.systemd.log.size(), 0u);
    w.radio.set({{"bluetooth.on", true}});
    CHECK(
        until(w.loop, [&] { return w.systemd.log == std::vector<std::string>{"start bluetooth.service"}; }));
    CHECK_EQ(refusal([&] { w.bluetooth.find(); }), "This radio's Bluetooth isn't working.");
    w.ready();
    CHECK_EQ(w.bluez.log[0], "agent DisplayOnly");
    CHECK(w.bluez.fake.value("/org/bluez/hci0", "org.bluez.Adapter1", "Powered") == true);
    w.radio.set({{"bluetooth.on", false}});
    CHECK(until(w.loop, [&] { return w.systemd.log.back() == "stop bluetooth.service"; }));
}

void finding_and_pairing() {
    World w;
    w.ready();
    w.find();
    const json found = w.bluetooth.status()["found"];
    for (const auto& d : found) CHECK(d["name"] != "Phone");
    CHECK_EQ(w.pair(headphones), "Connected to Headphones.");
    CHECK(w.radio.told("Connected to Headphones."));
    CHECK(w.bluez.at(headphones, "Trusted") == true && w.bluez.at(headphones, "Connected") == true);
    CHECK(std::ranges::find(w.bluez.log, "stop finding") != w.bluez.log.end());
    json now = w.bluetooth.status();
    CHECK_EQ(now["state"].get<std::string>(), "connected");
    CHECK_EQ(now["devices"][0]["battery_percent"].get<int>(), 70);

    CHECK_EQ(w.pair("00:11:22:33:44:88"), "It didn't answer. Put it in pairing mode and try again.");
    CHECK_EQ(refusal([&] { w.bluetooth.pair("no such"); }), "That device isn't there any more.");

    w.bluetooth.remove(headphones);
    CHECK(until(w.loop, [&] { return w.bluetooth.status()["devices"].empty(); }));
}

void looking_ends_by_itself() {
    World w;
    w.ready();
    w.bluetooth.find();
    CHECK(w.bluetooth.status()["job"]["what"] == "find");
    CHECK(until(w.loop, [&] { return w.bluetooth.status()["job"].is_null(); }, Millis(1000)));
    CHECK(until(w.loop, [&] { return w.bluez.log.back() == "stop finding"; }));
}

void codes() {
    World w;
    w.ready();
    w.find();
    CHECK(w.bluetooth.is_keyboard(keyboard) && !w.bluetooth.is_keyboard(headphones));
    CHECK_EQ(w.pair(keyboard), "Connected to Keyboard.");
    CHECK_EQ(w.radio.codes.size(), 2u);
    CHECK_EQ(w.radio.codes[0]["code"].get<std::string>(), "001234");
    CHECK_EQ(w.radio.codes[0]["name"].get<std::string>(), "Keyboard");
    CHECK_EQ(w.radio.codes[1]["seconds"].get<int>(), 0);  // and away again

    // Old keyboards want one that we make up.
    w.bluetooth.remove(keyboard);
    CHECK(until(w.loop, [&] { return w.bluetooth.status()["devices"].empty(); }));
    w.bluez.devices[1].asks = "pin";
    w.find();
    w.bluetooth.pair(keyboard);
    CHECK(until(w.loop, [&] { return w.bluez.code.size() == 6; }));
    CHECK(w.bluez.code.find_first_not_of("0123456789") == std::string::npos);
    CHECK(until(w.loop, [&] { return w.radio.codes.size() > 2; }));
    CHECK_EQ(w.radio.codes[2]["code"].get<std::string>(), w.bluez.code);
}

// What a stranger's device in range could try: nobody at the radio asked for it.
void strangers() {
    World w;
    w.ready();
    w.find();
    const auto ask = [&](const char* member, const char* signature, const json& values) {
        sd_bus_message* m = nullptr;
        sd_bus_message_new_method_call(w.theirs.raw(), &m, w.bluez.agent.c_str(),
                                       "/org/ox62/System/bluetooth", "org.bluez.Agent1", member);
        add_to_message(m, signature, values);
        int answer = 0;  // 1 yes, -1 no
        sd_bus_slot* slot = nullptr;
        sd_bus_call_async(
            w.theirs.raw(), &slot, m,
            [](sd_bus_message* r, void* to, sd_bus_error*) {
                *static_cast<int*>(to) = sd_bus_message_is_method_error(r, nullptr) ? -1 : 1;
                return 0;
            },
            &answer, 0);
        CHECK(until(w.loop, [&] { return answer != 0; }));
        sd_bus_slot_unref(slot);
        sd_bus_message_unref(m);
        return answer;
    };
    const std::string phone = w.bluez.path("00:11:22:33:44:77");
    CHECK_EQ(ask("RequestAuthorization", "o", json::array({phone})), -1);
    CHECK_EQ(ask("RequestConfirmation", "ou", {phone, 1}), -1);
    CHECK_EQ(ask("AuthorizeService", "os", {phone, "0000110b-0000-1000-8000-00805f9b34fb"}), -1);
    CHECK_EQ(ask("RequestPinCode", "o", json::array({phone})), -1);
    CHECK_EQ(w.radio.codes.size(), 0u);
    w.pair(headphones);
    CHECK_EQ(
        ask("AuthorizeService", "os", {w.bluez.path(headphones), "0000110b-0000-1000-8000-00805f9b34fb"}), 1);
}

void known_ones_are_called() {
    World w;
    w.ready();
    w.find();
    w.pair(headphones);
    w.pair(keyboard);
    w.bluez.log.clear();
    w.radio.set({{"bluetooth.on", false}});
    wait(w.loop, Millis(50));
    for (const char* a : {headphones, keyboard})
        w.bluez.fake.put(w.bluez.path(a), "org.bluez.Device1", {{"Connected", variant("b", false)}});
    w.radio.set({{"bluetooth.on", true}});
    CHECK(until(w.loop, [&] { return w.bluez.at(headphones, "Connected") == true; }));
    wait(w.loop, Millis(100));
    CHECK_EQ(std::ranges::count(w.bluez.log, "connect Headphones"), 1);
    CHECK_EQ(std::ranges::count(w.bluez.log, "connect Keyboard"), 0);
}

// One that can't be switched on says that it tried, each time. Asking again for each of those would never
// end.
void an_adapter_that_stays_off() {
    World w;
    int asked = 0;
    w.bluez.fake.on_set("org.bluez.Adapter1", "Powered", [&](const std::string& path, const json&) {
        ++asked;
        for (const char* state : {"off-enabling", "off"})
            w.bluez.fake.put(path, "org.bluez.Adapter1", {{"PowerState", variant("s", state)}});
        throw FakeError("org.bluez.Error.Failed", "Not powered");
    });
    w.bluez.add_adapter("hci0");
    CHECK(until(w.loop, [&] { return asked == 1; }));
    wait(w.loop, Millis(400));
    CHECK_EQ(asked, 1);
    CHECK(until(w.loop, [&] { return asked == 2; }));  // but it isn't given up
}
}  // namespace

int main() {
    new_root();
    switching();
    finding_and_pairing();
    looking_ends_by_itself();
    codes();
    strangers();
    known_ones_are_called();
    an_adapter_that_stays_off();
    return checks_failed();
}
