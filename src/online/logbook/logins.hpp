#pragma once
// The logins, keys and the certificate for the sites. Settings keeps them, and gives the secret ones to
// nobody but Online (and to Display, for whoever sits there). Here they are only in memory: none of them is
// ever written down, logged, or said again.
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../online.hpp"

namespace ox::online::logbook {
class Logins {
public:
    // changed: once with "" when they are first known, then with a site's id, or "hamqth", each time
    // something of its login is another one.
    Logins(Online& online, std::function<void(const std::string& site)> changed);

    bool known() const { return known_; }  // false until Settings has said all of them once
    // By the setting's name without "logbook.", like "qrz.key". Empty when there is none.
    std::string get(const std::string& name) const;
    bool has(const std::string& name) const { return !get(name).empty(); }
    // text, which comes from a site, cleaned, without anything of a login in it, and at most so many letters.
    std::string hide(const std::string& text, size_t most) const;

private:
    void ask();
    void take(const std::string& name, const std::string& value);

    Online& online_;
    Client settings_;
    std::function<void(const std::string&)> changed_;
    std::map<std::string, std::string> secrets_;
    size_t asked_ = 0;  // answers that are still to come
    bool all_came_ = true, known_ = false;
};
}  // namespace ox::online::logbook
