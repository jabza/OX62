#pragma once
// What System is busy with and you wait for, on a card wherever you are: the router's button, the clock from
// a time station, and writing the radio firmware.
#include <string>

#include "cards.hpp"
#include "services.hpp"

namespace ox {
class Display;
struct Card;

class Jobs {
public:
    explicit Jobs(Display& display);
    void look();  // something may be new: before the next picture

private:
    Card card_now();  // without a title when there's nothing to wait for

    Display& display_;
    Look versions_;
    CardLook shown_;          // it's only asked for again when something in it changes
    std::string dismissed_;   // the title of one that was cancelled, until its job is over
    uint32_t listening_ = 0;  // since when, for the time station
};
}  // namespace ox
