#pragma once
// data/settings.json: which settings there are, on which page, and what each row of them is. Its fields are
// explained in docs/services.md.
#include <string>
#include <vector>

#include "../services.hpp"

namespace ox {
struct Setting {
    enum class Kind { on_off, slider, list, text, action, info, submenu };
    Kind kind = Kind::info;
    std::string name, label, help, page, group, tab;
    bool same = false;  // the row it is inside of, shown again as the first one
    json entry;         // everything else that's said about it
    std::vector<Setting> inside;

    bool has(const char* key) const { return entry.contains(key); }
    std::string text(const char* key) const { return field(entry, key, ""); }
};

// The ones with a page, in their order. Read once; nothing when the file can't be read.
const std::vector<Setting>& all_settings();
// Also those inside another. Null for a name that isn't there.
const Setting* setting_named(const std::string& name);
// The one on a page that this is inside of. Null for one that is on a page itself.
const Setting* setting_around(const Setting& setting);
// Whether what it is for is built. If not, its row isn't there, and nothing else says a word about it either.
bool is_built(const std::string& name);
}  // namespace ox
