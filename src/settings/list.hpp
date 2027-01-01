#pragma once
// data/settings.json as the service uses it: which settings there are, how each one starts, and what it may
// be. The fields are explained in docs/services.md.
#include <map>
#include <string>
#include <vector>

#include "common/bus.hpp"
#include "common/text.hpp"

namespace ox {
class List {
public:
    explicit List(const json& file);  // throws when the file can't be right

    // One entry for each setting that has a value, by name. Actions, facts and submenus aren't here.
    const std::map<std::string, json>& all() const { return all_; }
    // The entry, or Refused for a name that isn't there.
    const json& at(const std::string& name) const;

    bool secret(const std::string& name) const { return at(name).value("secret", false); }
    bool kept(const std::string& name) const { return at(name).value("kept", true); }
    // The Linux users this setting is for, besides the person. Mostly there are none.
    std::vector<std::string> by(const std::string& name) const {
        return at(name).value("by", std::vector<std::string>());
    }

    // The value as it's stored, or Refused with what is wrong with it.
    json check(const std::string& name, const json& value) const;
    // What has to fit together. `values` has everything as it would be, `changed` only what someone is
    // changing.
    void check_together(const json& values, const json& changed) const;

private:
    void take(const json& entries);
    std::map<std::string, json> all_;
};

// Whether all of the text is as the pattern says (a POSIX extended regular expression).
bool fits(const std::string& text, const std::string& pattern);
}  // namespace ox
