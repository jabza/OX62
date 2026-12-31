// Bluetooth: the devices the radio knows, and finding a new one.
#include "../display.hpp"
#include "../words.hpp"
#include "setting_actions.hpp"
#include "settings_lists.hpp"

namespace ox {
using enum Column::Kind;

static std::string kind_words(const json& device) {
    const std::string kind = field(device, "kind", "");
    return kind == "headphones" ? tr("Headphones") : kind == "keyboard" ? tr("Keyboard") : "";
}

static const json& row_of(const json& rows, int i) {
    static const json nothing;
    return rows.is_array() && i >= 0 && i < int(rows.size()) ? rows[size_t(i)] : nothing;
}

static bool is_busy_with(const json& bluetooth, const json& device) {
    const json& job = field(bluetooth, "job");
    return field(job, "what", "") == "pair" && field(job, "id") == field(device, "id");
}

namespace {
class Devices : public SettingsList {
public:
    Devices(Display& d, const Setting& setting)
        : SettingsList(d, setting, {{28, left, 330, Colour::text}, {380, left, 160}, {772, right, 200}}) {}

    void update() override {
        const Look& look = display.known.bluetooth;
        list_.empty(tr("Nothing is paired yet."), tr("Press Find new, one page back."));
        const auto id = [&look](int i) { return field(row_of(look["devices"], i), "id", ""); };
        show(
            look["devices"].is_array() ? int(look["devices"].size()) : 0,
            [&look](int i) {
                const json& device = row_of(look["devices"], i);
                const int percent = field(device, "battery_percent", -1);
                const bool connected = field(device, "connected", false);
                return Row{.cells = {field(device, "name", ""), kind_words(device),
                                     !connected     ? ""
                                     : percent >= 0 ? tr("Connected, {1}%", {std::to_string(percent)})
                                                    : tr("Connected")}};
            },
            id);
    }

    std::optional<Button> choice() override {
        const json device = chosen();
        if (device.is_null()) return Button();
        const bool connected = field(device, "connected", false);
        return Button(connected ? tr("Disconnect") : tr("Connect"), "",
                      [this, connected, id = field(device, "id")](const Press&) {
                          change("System", "bluetooth_connect", {{"id", id}, {"on", !connected}});
                      });
    }

    Buttons buttons() override {
        Buttons out = SettingsList::buttons();
        const json device = chosen();
        if (device.is_null()) return out;
        out[3] = Button(tr("Remove"), "", [this, device](const Press&) {
            ask_first(display,
                      {.title = tr("Remove {1}?", {field(device, "name", "")}),
                       .words = tr("To use it again, pair it again."),
                       .deed = tr("Remove"),
                       .danger = true},
                      [this, id = field(device, "id")](const Press&) {
                          change("System", "bluetooth_remove", {{"id", id}});
                      });
        });
        return out;
    }

private:
    json chosen() const { return row_of(display.known.bluetooth["devices"], list_.chosen()); }
};

class FindDevices : public SettingsList {
public:
    FindDevices(Display& d, const Setting& setting)
        : SettingsList(d, setting, {{28, left, 330, Colour::text}, {380, left, 160}, {772, right, 200}}) {
        look();
    }

    void update() override {
        const Look& bluetooth = display.known.bluetooth;
        list_.empty(looking() ? tr("Looking for 30 seconds...") : tr("Nothing found."),
                    tr("Put it in pairing mode, close to the radio."));
        const auto id = [&bluetooth](int i) { return field(row_of(bluetooth["found"], i), "id", ""); };
        show(
            bluetooth["found"].is_array() ? int(bluetooth["found"].size()) : 0,
            [&bluetooth](int i) {
                const json& device = row_of(bluetooth["found"], i);
                return Row{.cells = {field(device, "name", ""), kind_words(device),
                                     is_busy_with(*bluetooth, device) ? tr("Pairing...") : ""}};
            },
            id);
        help_with_rows(looking() ? tr("Looking...") : tr("Put it in pairing mode first"));
    }

    std::optional<Button> choice() override {
        const json device = row_of(display.known.bluetooth["found"], list_.chosen());
        if (device.is_null()) return Button();
        if (is_busy_with(*display.known.bluetooth, device))
            return Button(tr("Stop"), "", [this](const Press&) { change("System", "bluetooth_stop"); });
        return Button(tr("Pair"), "", [this, id = field(device, "id")](const Press&) {
            change("System", "bluetooth_pair", {{"id", id}});
        });
    }

    Buttons buttons() override {
        Buttons out = SettingsList::buttons();
        out[1] = Button(tr("Look again"), "", [this](const Press&) { look(); });
        if (looking()) out[1].cannot(tr("It's still looking."));
        return out;
    }

private:
    void look() { change("System", "bluetooth_find"); }
    bool looking() const { return field(display.known.bluetooth["job"], "what", "") == "find"; }
};
}  // namespace

void open_bluetooth_devices(Display& display, const Values&, const Setting& setting) {
    display.open(std::make_unique<Devices>(display, setting));
}

void find_bluetooth(Display& display, const Values&, const Setting& setting) {
    display.open(std::make_unique<FindDevices>(display, setting));
}
}  // namespace ox
