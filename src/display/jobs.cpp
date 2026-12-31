#include "jobs.hpp"

#include <algorithm>
#include <cstdio>

#include "display.hpp"
#include "moment.hpp"
#include "words.hpp"

namespace ox {
constexpr int button_s = 120, station_s = 360, off_by_itself_s = 240;

Jobs::Jobs(Display& display)
    : display_(display),
      versions_(display.services, "System", "versions", [&display] { display.changed(); }) {}

static std::string minutes(int seconds) {
    char text[16];
    snprintf(text, sizeof text, "%d:%02d", seconds / 60, seconds % 60);
    return text;
}

static void time_left(CardLook& look, int left, int of) {
    left = std::clamp(left, 0, of);
    look.progress = left * 1000 / of;
    look.how_far = minutes(left);
}

static int left_until(const json& job) {
    return int(std::clamp(field(job, "until", 0.) - double(utc_now()), 0., 3600.));
}

static CardLook firmware_card(const json& job, const std::string& step) {
    CardLook look;
    if (step == "done") {
        look.title = tr("Done");
        look.lines = {tr("The radio switches off by itself when the time is up. Then switch it on again.")};
        time_left(look, left_until(job), off_by_itself_s);
        return look;
    }
    look.title = tr("Writing the radio firmware");
    look.lines = {tr("Don't switch off or unplug the radio.")};
    look.progress = std::clamp(field(job, "percent", 0), 0, 100) * 10;
    const int left = field(job, "left_s", -1);
    look.doing = step == "prepare" || left < 0 ? tr("Getting ready...")
                 : left < 5                    ? tr("Nearly done")
                            : tr("About {1} seconds left", {std::to_string((left + 4) / 5 * 5)});
    return look;
}

Card Jobs::card_now() {
    Card card;
    card.rank = Card::Rank::wait;
    const json& firmware = field(versions_["radio_firmware"], "job");
    if (const std::string step = field(firmware, "step", ""); !step.empty() && step != "download") {
        card.look = firmware_card(firmware, step);
        card.no_way_out = true;
        return card;
    }
    const json &network = display_.known.network["job"], &clock = display_.known.clock["job"];
    if (field(clock, "what", "") != "time_station") listening_ = 0;
    if (field(network, "what", "") == "button") {
        card.look.title = tr("Now press the WPS button on your router.");
        time_left(card.look, left_until(network), button_s);
        card.otherwise = [this] { display_.services.change("System", "wifi_stop"); };
    } else if (field(clock, "what", "") == "time_station") {
        if (!listening_) listening_ = std::max(now_ms(), 1u);
        const std::string name = field(clock, "name", "");
        const double hz = field(clock, "hz", 0.);
        card.look.title = tr("Set the clock from the radio");
        card.look.lines = {field(clock, "step", "") == "heard" ? tr("Heard it. Waiting for the next minute.")
                           : name.empty() || hz <= 0           ? tr("Listening for a time station...")
                                                     : tr("Listening for {1} on {2} MHz", {name, mhz(hz)})};
        time_left(card.look, station_s - int((now_ms() - listening_) / 1000), station_s);
        card.otherwise = [this] { display_.services.change("System", "clock_from_radio", {{"on", false}}); };
    }
    if (const auto cancel = card.otherwise)
        card.otherwise = [this, cancel, title = card.look.title] {
            dismissed_ = title;
            shown_ = {};
            cancel();
        };
    return card;
}

void Jobs::look() {
    Card card = card_now();
    if (card.look.title != dismissed_) dismissed_.clear();
    if (!dismissed_.empty() || card.look == shown_) return;
    const bool over = card.look.title.empty();
    shown_ = card.look;
    if (over)
        display_.answered(Card::Rank::wait);
    else
        display_.ask(std::move(card));
}
}  // namespace ox
