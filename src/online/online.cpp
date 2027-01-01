#include "online.hpp"

#include "common/paths.hpp"
#include "countries.hpp"
#include "hostile.hpp"

namespace ox::online {
Around around_the_radio() {
    Around a;
    a.card = paths::data("online");
    a.memory = paths::run("online");
    a.voacap = {"/usr/bin/voacapl", paths::share("voacap"), paths::run("online/forecast")};
    return a;
}

Online::Online(Bus& bus, Around around)
    : bus_(bus),
      clock_(std::move(around.clock)),
      card_(std::move(around.card)),
      memory_(std::move(around.memory)),
      settings_(bus),
      ask_radio_(bus, "Radio"),
      stations_(bus, "Stations"),
      fetcher_(bus.loop(), clock_, memory_, std::move(around.fetch)),
      sky_(bus.loop(), clock_, fetcher_, card_, std::move(around.voacap),
           [this] { tell_parts([](Part& p) { p.sky_changed(); }); }) {
    settings_.when_ready([this] { start(); });
    stations_.follow("place", [this](const json& p) { place_is(p); });
    ask_radio_.follow("state", [this](const json& s) { radio_says(s); });
    ask_radio_.on_presence([this](bool there) {
        if (!there) radio_says(nullptr);
    });
}

Online::~Online() {
    parts_.clear();  // while everything they use is still there
}

void Online::start() {
    started_ = true;
    for (const auto& p : parts_) p->start();
}

template <class Fn>
void Online::tell_parts(Fn fn) {
    if (!started_) return;
    for (const auto& p : parts_) fn(*p);
}

void Online::place_is(const json& place) {
    Home h;
    h.grid = text_of(place, "grid", 8);
    h.cc = text_of(place, "cc", 2);
    h.country = text_of(place, "country", 60);
    const auto lat = number_of(place, "lat"), lon = number_of(place, "lon");
    // Without a grid square Stations has the country's capital, which is too far from many.
    if (lat && lon && !h.grid.empty()) h.at = Position{*lat, *lon};
    h.continent = h.at ? continent_of(h.cc, h.at) : "";
    if (h == home_) return;
    home_ = std::move(h);
    tell_parts([](Part& p) { p.home_changed(); });
}

void Online::radio_says(const json& state) {
    radio_ = state;
    if (borrow_) borrow_->radio_says(state);
    tell_parts([](Part& p) { p.radio_changed(); });
}

void Online::borrowed_by(Borrow* borrow) {
    if (borrow && borrow_) throw Refused("Something else is using the radio.");
    borrow_ = borrow;
}
}  // namespace ox::online
