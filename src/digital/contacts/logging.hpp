#pragma once
// What goes to the Logbook: contacts, each once and none lost, and everybody who was heard. PSK Reporter
// gets its reports from there.
#include <deque>
#include <functional>
#include <string>

#include "common/bus.hpp"

namespace ox::digital::contacts {
class Logging {
public:
    explicit Logging(Bus& bus) : loop_(bus.loop()), logbook_(bus, "Logbook") {
        logbook_.on_presence([this](bool there) {
            if (there) add_next();
        });
    }
    ~Logging() {
        loop_.cancel(again_);
        loop_.cancel(telling_);
    }
    Logging(const Logging&) = delete;
    Logging& operator=(const Logging&) = delete;

    // saved gets its number in the Logbook, or 0 when the same one is there already. While the Logbook isn't
    // there, this waits for it. refused gets the sentence for anything else.
    struct Told {
        std::function<void(int64_t id)> saved;
        std::function<void(const std::string& why)> refused;
    };
    void add(json contact, Told told);
    void change(const json& contact) { logbook_.change("contact_change", contact); }

    void heard(json station);  // call, grid, hz, mode, snr, time

private:
    void add_next();
    void tell_heard();

    struct Waiting {
        json contact;
        Told told;
    };
    Loop& loop_;
    Client logbook_;
    std::deque<Waiting> waiting_;
    bool adding_ = false;
    json heard_ = json::array();
    Loop::Id again_ = 0, telling_ = 0;
};
}  // namespace ox::digital::contacts
