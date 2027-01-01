#pragma once
// Who has a callsign, and where: HamQTH's free callbook, www.hamqth.com/developers.php, for a person who has
// a login there. It's asked once for each callsign, when a person has typed it, and never by itself.
#include <deque>
#include <functional>
#include <map>
#include <string>

#include "../online.hpp"
#include "logins.hpp"

namespace ox::online::logbook {
struct Person {
    std::string name, qth, grid;
    double time = 0;  // when HamQTH was asked
};
// An answer about one callsign. Empty when it says nothing that can be used.
Person read_person(const std::string& body, const std::string& call);

class Callbook {
public:
    // changed: when there is something new to say.
    Callbook(Online& online, const Logins& logins, std::function<void()> changed);

    // {name, qth, grid}, or {} while that isn't known. Then it's asked, and changed is called.
    json look_up(const std::string& call);
    void login_changed();
    std::string message() const;  // what is wrong with the login, or empty

private:
    void next();
    void log_in();
    void ask(const std::string& call);
    bool answered(const Reply& r);
    void keep();
    bool has_login() const;

    Online& online_;
    const Logins& logins_;
    std::function<void()> changed_;
    std::map<std::string, Person> known_;
    std::deque<std::string> waiting_;
    std::string asking_for_, token_;
    double token_until_ = 0;
    bool asking_ = false, refused_ = false, logged_in_again_ = false;
};
}  // namespace ox::online::logbook
