#pragma once
// Two system copies, and the proof that this one works.
//
// The startup code counts every start as a failed one until it's told otherwise, and after three it starts
// the other copy. So each time, when Radio, Settings, Display and Sound have been there for a minute without
// a break, this says so. If System itself doesn't work nobody says it, which is right: without it there would
// be no next update.
#include <string>
#include <vector>

#include "kept.hpp"
#include "remote.hpp"
#include "screen.hpp"

namespace ox::system {
class Trial {
public:
    Trial(Bus& bus, Kept& kept, Remote& rauc, Screen& screen, std::string version,
          Millis proof = Millis(60'000));

    // "A" or "B", as the startup code calls the copy that runs. Empty when there is only one system, as on a
    // computer.
    const std::string& mine() const { return mine_; }
    std::string other() const { return mine_ == "A" ? "B" : mine_ == "B" ? "A" : ""; }
    // What is on a copy, as far as we were told; or empty.
    std::string version_on(const std::string& copy) const;

    void on_other(const std::string& version);   // empty: nothing that starts, as while it's written over
    void installed(const std::string& version);  // on the other copy: it starts next, and has to prove itself
    // The version on the other copy used up its tries, so nobody should be sent back to it.
    bool other_failed() const;
    void other_starts_next();  // so it has tries left: VOL was held to start this one, and nothing failed
    void back_by_hand();       // so that the old one doesn't say the new one failed

private:
    void at_start();
    void someone_changed();
    void proved();

    Loop& loop_;
    Kept& kept_;
    Remote& rauc_;
    Screen& screen_;
    std::string version_, mine_;
    Millis proof_;
    std::vector<Bus::Watch> watches_;
    std::vector<bool> there_;
    Loop::Id timer_ = 0;
    bool done_ = false;
};
}  // namespace ox::system
