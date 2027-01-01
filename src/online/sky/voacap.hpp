#pragma once
// Asks VOACAP how well a signal comes through: voacapl 0.7.7 (https://github.com/jawatson/voacapl), a program
// of its own that reads a deck of cards from a file, as its first users did, and writes tables. Which
// settings are right, and how the tables are read, was tried out against what was really heard.
#include <atomic>
#include <optional>
#include <string>
#include <vector>

#include "common/geo.hpp"

namespace ox::online {
struct Circuit {
    Position from, to;
    std::vector<double> mhz;  // at most 11, each from 2 to 30
};

struct Deck {
    int year = 0, month = 0;
    double sunspots = 0;
    int first_hour = 1, last_hour = 24;  // UTC. 24 is midnight
    std::vector<Circuit> circuits;
};

// By circuit, hour and frequency: how far a voice from a sender of 1,000 W is over the noise, in dB, on the
// middle one of the month's days. Nothing is "not a number".
using Signals = std::vector<std::vector<std::vector<float>>>;

std::string cards(const Deck& deck);
// Nothing when an hour is missing. VOACAP says "done" also when it has given up.
std::optional<Signals> read_tables(const std::string& text, const Deck& deck);

struct Voacap {
    std::string program;  // /usr/bin/voacapl
    std::string tables;   // the folder of tools/forecast/make_tables.py
    std::string work;     // a folder in memory, for its files

    bool is_there() const;
    // Waits for it, so it runs on a worker.
    std::optional<Signals> ask(const Deck& deck, const std::atomic<bool>& ending) const;
};
}  // namespace ox::online
