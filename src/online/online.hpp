#pragma once
// The Online service: what comes from the internet, and what belongs to it. It has several names on D-Bus,
// one for each part that offers something: see part.hpp, and docs/services.md for what they offer.
//
// This class is what the parts work through, and has one of everything: one clock, one way to fetch
// (fetch/fetcher.hpp), one way to borrow the radio (borrow.hpp), two stores, and the sky (sky/sky.hpp) with
// the forecast.
//
// What comes from a site was written by a stranger. It's read with hostile.hpp, in functions that do nothing
// else, and nothing that can be reached from here sends with the radio: Online has no Send at D-Bus.
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "borrow.hpp"
#include "clock.hpp"
#include "common/bus.hpp"
#include "common/geo.hpp"
#include "common/settings.hpp"
#include "fetch/fetcher.hpp"
#include "part.hpp"
#include "sky/sky.hpp"
#include "store.hpp"

namespace ox::online {
// Where the radio is, as Stations has it from the settings.
struct Home {
    std::string grid;
    std::optional<Position> at;
    std::string cc, country;  // "GB", "United Kingdom"
    std::string continent;    // "EU", or empty

    bool operator==(const Home& o) const {
        return grid == o.grid && cc == o.cc && at.has_value() == o.at.has_value() &&
               (!at || (at->lat == o.at->lat && at->lon == o.at->lon));
    }
};

// What is on a real radio as it says here, and what the tests have of their own.
struct Around {
    Clock clock;
    Fetcher::Around fetch;
    std::string card, memory;  // folders
    Voacap voacap;
};
Around around_the_radio();

class Online {
public:
    Online(Bus& bus, Around around);
    ~Online();
    Online(const Online&) = delete;
    Online& operator=(const Online&) = delete;

    void add(std::unique_ptr<Part> part) { parts_.push_back(std::move(part)); }

    Bus& bus() { return bus_; }
    Loop& loop() { return bus_.loop(); }
    const Clock& clock() const { return clock_; }
    Settings& settings() { return settings_; }
    Fetcher& fetcher() { return fetcher_; }
    Sky& sky() { return sky_; }
    const Store& card() const { return card_; }      // stays when the radio is switched off
    const Store& memory() const { return memory_; }  // goes then, but not when this service starts again
    const Home& home() const { return home_; }
    const json& radio() const { return radio_; }  // Radio's `state`, null while it's away

    // For Borrow alone.
    Client& ask_radio() { return ask_radio_; }
    void borrowed_by(Borrow* borrow);

private:
    void start();
    void place_is(const json& place);
    void radio_says(const json& state);
    template <class Fn>
    void tell_parts(Fn fn);

    Bus& bus_;
    Clock clock_;
    Store card_, memory_;
    Settings settings_;
    Client ask_radio_, stations_;
    Fetcher fetcher_;
    Sky sky_;
    Home home_;
    json radio_;
    Borrow* borrow_ = nullptr;
    bool started_ = false;
    std::vector<std::unique_ptr<Part>> parts_;  // last, as they use all of the above
};
}  // namespace ox::online
