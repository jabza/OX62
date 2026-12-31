#pragma once
// Whom you're talking to in Morse: {TO} in the messages of MSG and Chat. The radio reads it from what they
// send, you can type it, and a station from Activity has it already.
#include <string>

#include "services.hpp"

namespace ox {
struct Whom {
    std::string call;      // empty: nobody knows
    bool certain = false;  // without it, it was read only once: you have to look at it before it's sent
    bool operator==(const Whom&) const = default;
    std::string words() const { return certain || call.empty() ? call : call + "?"; }
};

class TheirCall {
public:
    struct Now {
        double hz = 0;
        json from;  // of Morse's "reading": {call, certain, how: "cq", "de" or "alone", time}, or null
        bool live = false;  // somebody is being read
        std::string activity, mine;
    };
    const Whom& follow(const Now& now);  // each time something may have changed

    void typed(const std::string& call, double hz);  // an empty one: the next one that is read
    // A message of yours has begun to go out. his is who was in it, if anybody.
    void sent(const std::string& text, const std::string& his, double hz);

private:
    enum class From { nobody, activity, read, sent, typed } from_ = From::nobody;
    void forget(const json& read);
    Whom whom_;
    double hz_ = 0, time_ = 0;     // where they were, and when the line with their callsign began
    json old_;                     // what was read before you called anyone, said goodbye or tuned away
    json last_;                    // what was read, as it was last seen
    std::string here_, not_here_;  // Activity's station, and the one you called CQ over or took out
    bool unfinished_ = false;      // they had only sent a callsign so far
    bool over_ = false;    // you've said goodbye
    bool called_ = false;  // you've called anyone, so one who sends only a callsign means you
};
}  // namespace ox
