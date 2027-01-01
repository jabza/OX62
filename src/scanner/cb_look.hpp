#pragma once
// Which CB channels somebody is talking on, seen in the spectrum: a picture that is 384 kHz wide shows more
// than thirty of them at once. What it shows is only a hint. One strong station lifts the channels beside
// it, so the signal meter has the last word.
#include <cstdint>
#include <optional>
#include <vector>

#include "engine.hpp"
#include "lists.hpp"
#include "picture.hpp"

namespace ox::scanner {
constexpr int cb_zoom = 1;  // the widest picture

class CbLook {
public:
    struct Bar {
        std::optional<double> dbm;  // the strongest near the channel. Empty: never seen
        Ms seen = 0;
    };

    void start(const std::vector<Place>& channels);

    // Where to tune to, one after the other, to see them all.
    const std::vector<int64_t>& places() const { return places_; }

    // What a picture shows: now is when.
    void picture(Ms now, const Line& l);
    const std::vector<Bar>& bars() const { return bars_; }
    std::optional<double> quiet() const;  // what a channel shows with nobody on it

    // The channels that show something, strongest first.
    std::vector<size_t> busy() const;
    // The ones that show the least: what the meter says there is what quiet is.
    std::vector<size_t> quietest(size_t how_many) const;

private:
    std::vector<int64_t> channels_, places_;
    std::vector<Bar> bars_;
};
}  // namespace ox::scanner
