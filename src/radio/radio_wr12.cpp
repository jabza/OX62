// What Radio does about a WR12: when nothing may be sent because of it, when it may leave its bypass, where
// the dial goes when it's gone, and what a person is told and asked. wr12.hpp has the thing itself.
#include <cmath>
#include <cstdio>

#include "radio.hpp"

namespace ox {
using namespace std::chrono_literals;

namespace {
// Its USB can stumble, and at the start it takes a moment to be there.
constexpr Millis missing_for{10'000};
constexpr auto packets_come = 500ms;

std::string in_mhz(int64_t hz) {
    char text[32];
    std::snprintf(text, sizeof text, "%.3f MHz", static_cast<double>(hz) / 1e6);
    return text;
}
}  // namespace

const char* Radio::why_not_wr12() const {
    const radio::Wr12::Status& w = wr12_.status();
    if (w.asks) return "Say first whether a WR12 is plugged in: Settings, Radio, WR12.";
    if (w.lost) return "The WR12 was pulled out while it listened. See Settings, Radio, WR12.";
    if (tuning_.on_wr12(tuning_.hz())) return "The WR12 is only for listening.";
    if (w.safe) return nullptr;
    if (w.silent) return "The WR12 isn't working right. Pull it out and plug it in again.";
    return "Wait until the WR12 has let go of the antenna.";
}

// All its bands, as it said itself.
bool Radio::table_is_shut() const {
    return chip_.up && !chip_.spoiled && chip_.table == chip::BandTable{};
}

bool Radio::looks_shut() const {
    return table_is_shut() && !chip_.pressed && shut_since_ && link_.written() >= *shut_since_ &&
           !sending_.ours() && !sending_.stuck() && last_ && !last_->sending &&
           Clock::now() - last_packet_ < packets_come;
}

// The link writes on a thread of its own, so an older word about the chip's table can still be on its way to
// us when we see that the new settings are written. What is posted now comes after that one.
void Radio::look_if_shut() {
    if (!looks_shut()) surely_shut_ = false;
    if (looks_shut() && !surely_shut_ && !asked_if_shut_) {
        asked_if_shut_ = true;
        loop().post([this, since = shut_since_] {
            asked_if_shut_ = false;
            surely_shut_ = looks_shut() && shut_since_ == since;
            wr12_.judge();
        });
    }
    wr12_.judge();
}

// Until it has let go the chip doesn't go back to the dial. 5.06 MHz is outside every band that Xiegu gave
// the chip, so it doesn't send there even before they are shut, or when it has opened them again by itself.
bool Radio::on_wr12_if() const {
    return tuning_.on_wr12(tuning_.hz()) || wr12_.status().out || (wr12_.may_be_out() && !table_is_shut());
}

bool Radio::waits_for_wr12() const {
    const radio::Wr12::Status& w = wr12_.status();
    return tuning_.on_wr12(tuning_.hz()) ? !w.receiving || w.refused : on_wr12_if();
}

// Before everything else in apply(), because it can move the dial.
void Radio::follow_wr12() {
    const radio::Wr12::Status& w = wr12_.status();
    if (!w.one) wr12_goes_ = false;
    if (wr12_goes_ && w.safe) {
        wr12_goes_ = false;
        tuning_.place.wr12[wr12_.id()] = false;
        wr12_.answers(tuning_.place.wr12);
    }
    const bool up_there = tuning_.on_wr12(tuning_.hz());
    tuning_.wr12 = !wr12_goes_ && (w.ready || up_there);
    tuning_.place.wr12_out = wr12_.may_be_out();

    if (up_there && !w.receiving) {
        if (!wr12_missing_) wr12_missing_ = loop().after(missing_for, [this] { wr12_is_missing(); });
    } else {
        loop().cancel(std::exchange(wr12_missing_, 0));
    }
    if (w.ready && std::exchange(wr12_is_new_, false))
        wr12_news("The WR12 is ready. The dial goes up to 1 GHz now.", true);
    if (std::exchange(wr12_was_silent_, w.silent) < w.silent)
        wr12_news("The WR12 isn't working right. Pull it out and plug it in again.");
    if (w.refused && up_there && wr12_said_no_to_ != tuning_.hz()) {
        wr12_said_no_to_ = tuning_.hz();
        wr12_news("The WR12 can't hear " + in_mhz(tuning_.hz()) + ".");
    }
    tell("wr12", wr12_state(), told_wr12_);
    if (std::pair now{tuning_.region, tuning_.ranges()}; now != bands_for_) {
        bands_for_ = std::move(now);
        tell("bands", all_bands(), told_bands_);
    }
}

// Display says it.
void Radio::wr12_news(const std::string& text, bool good) {
    wr12_news_ = {{"number", ++wr12_news_count_}, {"text", text}, {"good", good}};
}

void Radio::wr12_is_missing() {
    wr12_missing_ = 0;
    const radio::Wr12::Status& w = wr12_.status();
    if (!tuning_.on_wr12(tuning_.hz()) || w.receiving) return;
    tuning_.leave_wr12();
    const std::string why = !w.one    ? "The WR12 is gone"
                            : w.ready ? "The WR12 can't be used now"
                                      : "The WR12 isn't working right";
    wr12_news(why + ", so you're back on " + in_mhz(tuning_.hz()) + ".");
    apply();
}

// The switch in Settings, and the answer to what the radio asks when something is plugged in or was pulled
// out.
void Radio::answer_wr12(bool is_one) {
    const radio::Wr12::Status& w = wr12_.status();
    const std::string id = wr12_.id();
    if (is_one) {
        if (id.empty()) throw Refused("No WR12 is plugged in.");
        wr12_goes_ = false;
        wr12_is_new_ = !w.ready;
    } else if (w.one) {
        // Whoever switches it off can't know whether its relay moved. Only the WR12 does.
        if (w.silent) throw Refused("It doesn't say whether it let go of the antenna. Pull it out first.");
        wr12_goes_ = true;
        tuning_.leave_wr12();
        return apply();
    } else if (w.lost) {
        wr12_.gone_for_good();
        return apply();
    }
    if (!id.empty()) tuning_.place.wr12[id] = is_one;
    wr12_.answers(tuning_.place.wr12);
    apply();
}

json Radio::wr12_state() const {
    const radio::Wr12::Status& w = wr12_.status();
    json j{{"shown", w.there || w.lost}, {"on", w.one && !wr12_goes_}, {"question", nullptr},
           {"words", "Not in use"},      {"news", wr12_news_},         {"others", w.others}};
    if (w.asks) {
        j["question"] = "is_it_one";
        j["words"] = "Is it one?";
    } else if (w.lost) {
        j["question"] = "is_it_out";
        j["words"] = "Pulled out while it listened";
        j["on"] = true;
    } else if (w.one) {
        j["words"] = w.silent                                              ? "Not working right"
                     : w.receiving                                         ? "Listening"
                     : w.ready && w.safe && !tuning_.on_wr12(tuning_.hz()) ? "Ready"
                                                                           : "One moment";
    }
    return j;
}
}  // namespace ox
