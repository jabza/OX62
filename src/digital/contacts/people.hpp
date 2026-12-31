#pragma once
// What Stations and the Logbook know of everybody who was heard. They are asked once for each, all of a
// turn together, and the Logbook again when a contact was added to it.
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "common/bus.hpp"
#include "digital/turn_clock.hpp"
#include "known.hpp"

namespace ox::digital::contacts {
class People {
public:
    // told is called when more is known than before.
    People(Bus& bus, const Clock& clock, std::function<void()> told);
    ~People() { loop_.cancel(asking_); }
    People(const People&) = delete;
    People& operator=(const People&) = delete;

    // The contacts that count are those on this band and in this mode.
    void here(const std::string& band, const std::string& mode);
    void me(const std::string& call);
    void want(const std::string& call);

    std::optional<Known> find(const std::string& call) const;    // what is known so far
    std::optional<Known> all_of(const std::string& call) const;  // nothing before the Logbook has answered
    const Home& home() const { return home_; }

private:
    struct Person {
        Known known;
        bool placed = false, looked_up = false;
    };
    void soon();
    void ask();
    void countries(const json& answer);
    void look_up(const std::vector<std::string>& calls);

    Loop& loop_;
    const Clock& clock_;
    std::function<void()> told_;
    Client stations_, logbook_;
    std::map<std::string, Person> people_;
    std::set<std::string> wanted_;
    std::string band_, mode_, me_;
    int question_ = 0;  // an answer about another band comes too late
    Home home_;
    Loop::Id asking_ = 0;
};
}  // namespace ox::digital::contacts
