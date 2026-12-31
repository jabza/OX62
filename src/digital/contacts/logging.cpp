#include "logging.hpp"

#include <utility>

namespace ox::digital::contacts {
namespace {
constexpr Millis try_again(5000), together(2000);
constexpr size_t most_heard = 1000;
constexpr const char* there_already = "That contact is saved already.";  // what the Logbook says then
}  // namespace

void Logging::add(json contact, Told told) {
    waiting_.push_back({std::move(contact), std::move(told)});
    add_next();
}

void Logging::add_next() {
    if (adding_ || waiting_.empty()) return;
    adding_ = true;
    logbook_.change("contact_add", waiting_.front().contact, [this](const Answer& a) {
        adding_ = false;
        // It may have been saved though its answer was lost. The Logbook takes the same one only once.
        if (!a.ok && !a.refused) {
            loop_.cancel(again_);
            again_ = loop_.after(try_again, [this] {
                again_ = 0;
                add_next();
            });
            return;
        }
        const Waiting w = std::move(waiting_.front());
        waiting_.pop_front();
        if (a.ok || a.error == there_already)
            w.told.saved(a.ok ? a.value.value("id", int64_t{0}) : 0);
        else
            w.told.refused(a.error);
        add_next();
    });
}

void Logging::heard(json station) {
    if (heard_.size() < most_heard) heard_.push_back(std::move(station));
    if (!telling_)
        telling_ = loop_.after(together, [this] {
            telling_ = 0;
            tell_heard();
        });
}

void Logging::tell_heard() {
    logbook_.listen("heard_add", std::exchange(heard_, json::array()));
}
}  // namespace ox::digital::contacts
