#pragma once
// The radio for Chat and for the lessons: in Morse, and for a lesson in a place where the key makes its tone,
// without the power to send. Radio lays it over what the person had, and takes it all away again when it's
// given back or when this program ends.
#include <functional>
#include <string>

#include "common/bus.hpp"

namespace ox::morse {
class Borrow {
public:
    struct Told {
        std::function<void()>
            there;  // in Morse, and where it was asked to be. Again when Radio has restarted
        std::function<void(const std::string& why)> lost;  // or it couldn't be had. A sentence
    };
    explicit Borrow(Bus& bus);

    void for_chat(Told told) { take({{"why", "Chat"}, {"touch", "share"}}, false, std::move(told)); }
    // Nothing can be sent: that's Radio's to see to, from before the first note until the lesson is over.
    void for_practice(Told told);
    // stay: where it is and in Morse, as the person has tuned somewhere meanwhile.
    // alone: nobody closed it. After a lesson Radio then sends nothing until somebody presses a button, as
    // the hand on the key may not know that it's over.
    void give_back(bool stay, bool alone = false);
    void radio_says(const json& state);  // null while Radio is away

private:
    void take(json wanted, bool in_a_ham_band, Told told);
    void ask();
    void set_up();
    json place() const;
    void lose(const std::string& why);

    Client radio_;
    Told told_;
    json wanted_, state_, may_send_ = json::array();
    bool ham_band_ = false;
    bool wants_ = false, asked_ = false, has_ = false;
    int turn_ = 0;  // answers to an earlier one are too late
};
}  // namespace ox::morse
