#include "networks.hpp"

#include <algorithm>

#include "../display.hpp"
#include "../moment.hpp"
#include "../words.hpp"
#include "keyboard.hpp"
#include "setting_actions.hpp"
#include "settings_lists.hpp"

namespace ox {
using enum Column::Kind;

static std::string too_short(const std::string& text) {
    return text.size() < 8 ? tr("A Wi-Fi password has at least 8 letters.") : "";
}

static void send_join(Display& display, const std::string& name, const std::string& password, bool hidden) {
    json args{{"name", name}};
    if (!password.empty()) args["password"] = password;
    if (hidden) args["hidden"] = true;
    display.services.change("System", "wifi_join", args);
}

void join(Display& display, const json& row) {
    const std::string name = field(row, "name", "");
    if (!field(row, "can_join", true))
        return display.say(tr("The radio can't join this kind of network."), MessageLook::Kind::warn);
    if (!field(row, "locked", false) || field(row, "saved", false))
        return send_join(display, name, "", false);
    ask_text(display, {.title = tr("Password for {1}", {name}),
                       .help = tr("8 to 63 letters"),
                       .least = 8,
                       .most = 63,
                       .secret = true,
                       .button = tr("Join"),
                       .check = too_short,
                       .done = [&display, name](const std::string& text, const Press&) {
                           send_join(display, name, text, false);
                       }});
}

void join_hidden(Display& display, const Values&, const Setting&) {
    const auto password = [&display](const std::string& name) {
        ask_text(display,
                 {.title = tr("Password for {1}", {name}),
                  .help = tr("Nothing if it has none"),
                  .least = 0,
                  .most = 63,
                  .secret = true,
                  .button = tr("Join"),
                  .check = [](const std::string& text) { return text.empty() ? "" : too_short(text); },
                  .done = [&display, name](const std::string& text,
                                           const Press&) { send_join(display, name, text, true); }});
    };
    ask_text(display, {.title = tr("Name of the network"),
                       .help = tr("Exactly as it's written on the router"),
                       .most = 32,
                       .button = tr("Next"),
                       .done = [password](const std::string& name, const Press&) { password(name); }});
}

bool is_joining(const json& network, const std::string& name) {
    const json& job = field(network, "job");
    return field(job, "what", "") == "join" && field(job, "name", "") == name;
}

std::string network_words(const json& network, const json& row) {
    if (is_joining(network, field(row, "name", ""))) {
        const json& job = field(network, "job");
        const int at = field(job, "try", 1);
        return at < 2 ? tr("Joining")
                      : tr("Try {1} of {2}", {std::to_string(at), std::to_string(field(job, "tries", 3))});
    }
    if (field(row, "joined", false) && field(network, "state", "") == "joined") return tr("Joined");
    if (!field(row, "saved", false)) return "";
    return field(row, "bars", 0) > 0 ? tr("Saved") : tr("Saved, not in range");
}

std::string no_networks(const Look& network, const Look& list) {
    const std::string state = network.get("state", "");
    if (state == "missing") return tr("This radio's Wi-Fi isn't working.");
    if (state == "off") return tr("Wi-Fi is off.");
    if (state == "hotspot") return tr("The radio is a hotspot now.");
    return list.known() ? tr("No networks found yet.") : tr("Looking for networks...");
}

std::string about_networks(const Look& network) {
    const std::string state = network.get("state", "");
    // System says "" when it has looked for the internet and there is none.
    if (state == "joined" && network["internet"] == json(""))
        return tr(
            "Joined, but there's no internet. It may want you to sign in on a web page, which the radio "
            "can't do. Your phone's hotspot works.");
    return state == "joined" || state == "not_joined" || state == "joining"
               ? tr("Yours isn't here? The radio only sees 2.4 GHz Wi-Fi.")
               : "";
}

void NetworkSearch::again(Display& display) {
    const std::string state = display.known.network.get("state", "");
    if (state != "joined" && state != "not_joined") return;
    if (asked_ && now_ms() - asked_ < 10'000) return;
    asked_ = std::max(now_ms(), 1u);
    display.services.listen("System", "wifi_scan");
}

namespace {
class Networks : public SettingsList {
public:
    Networks(Display& d, const Setting& setting)
        : SettingsList(d, setting,
                       {{28, left, 260, Colour::text}, {300, bars}, {380, lock}, {460, left, 290}}, 9),
          networks_(d.services, "System", "wifi_networks", [this] { changed(); }) {}

    void update() override {
        search_.again(display);
        const Look& network = display.known.network;
        const std::string state = network.get("state", "");
        help(state == "joined" || state == "not_joined" ? tr("Looking for more...") : "");
        under_.show(about_networks(network));
        list_.empty(no_networks(network, networks_), state == "off" ? tr("Turn it on, one page back.") : "");
        const auto name = [this](int i) { return field(networks_.row(i), "name", ""); };
        show(
            state == "off" || state == "missing" ? 0 : networks_.rows(),
            [this, &network](int i) {
                const json& row = networks_.row(i);
                return Row{
                    .cells = {field(row, "name", ""), std::to_string(std::clamp(field(row, "bars", 0), 0, 4)),
                              field(row, "locked", false) ? "1" : tr("open"), network_words(*network, row)}};
            },
            name);
    }

    std::optional<Button> choice() override {
        const json row = chosen();
        if (row.is_null()) return Button();
        if (is_joining(*display.known.network, field(row, "name", "")))
            return Button(tr("Stop"), "", [this](const Press&) { change("System", "wifi_stop"); });
        if (field(row, "joined", false))
            return Button(tr("Disconnect"), "", [this](const Press&) { change("System", "wifi_leave"); });
        return Button(tr("Join"), "", [this, row](const Press&) { join(display, row); });
    }

    Buttons buttons() override {
        Buttons out = SettingsList::buttons();
        const json row = chosen();
        if (!field(row, "saved", false)) return out;
        out[3] = Button(tr("Forget"), "", [this, name = field(row, "name", "")](const Press&) {
            ask_first(display,
                      {.title = tr("Forget {1}?", {name}),
                       .words = tr("You'll need the password again."),
                       .deed = tr("Forget"),
                       .danger = true},
                      [this, name](const Press&) { change("System", "wifi_forget", {{"name", name}}); });
        });
        return out;
    }

private:
    json chosen() const { return networks_.row(list_.chosen()); }

    Look networks_;
    NetworkSearch search_;
    Drawn<std::string> under_{root, under_list_box, draw_under_list};
};
}  // namespace

void open_networks(Display& display, const Values&, const Setting& setting) {
    display.open(std::make_unique<Networks>(display, setting));
}
}  // namespace ox
