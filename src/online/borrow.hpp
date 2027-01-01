#pragma once
// The radio, borrowed to listen on another frequency. Nothing can be sent meanwhile, and the first touch at
// the radio ends it. As long as one of these exists the radio is borrowed; when it goes, or this program
// does, all is as the person had it. This is the only file of ox62-online that turns the radio.
//
// Radio knows us by our connection, which all parts share. So there is only one of these at a time.
#include <functional>
#include <memory>
#include <string>

#include "common/bus.hpp"

namespace ox::online {
class Online;

struct Wanted {
    std::string why;  // "beacons", for Radio's state
    int64_t hz = 0;
    std::string mode;             // "cw"
    int low_hz = 0, high_hz = 0;  // the filter. 0: the one the mode has
    bool speaker = true;
    bool untouched = false;  // without NR, NB and notch, which a decoder can't do with
};

class Borrow {
public:
    // there is called each time the radio is where it was asked to be. lost when it couldn't be had or was
    // taken back, with why: a sentence. Then this is of no use any more, and may be deleted from in there.
    // Refused when another part has one.
    Borrow(Online& online, Wanted wanted, std::function<void()> there,
           std::function<void(const std::string& why)> lost);
    ~Borrow();
    Borrow(const Borrow&) = delete;
    Borrow& operator=(const Borrow&) = delete;

    void move(int64_t hz);
    void radio_says(const json& state);  // from Online

private:
    void tune();
    void lose(const std::string& why);

    Online& online_;
    Wanted wanted_;
    std::function<void()> arrived_;
    std::function<void(const std::string&)> lost_;
    bool has_ = false;
    int moves_ = 0;
    std::shared_ptr<void> alive_ = std::make_shared<char>();
};
}  // namespace ox::online
