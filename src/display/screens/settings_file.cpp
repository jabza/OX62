#include "settings_file.hpp"

#include <fstream>

#include "common/log.hpp"
#include "common/paths.hpp"

namespace ox {
static Setting::Kind kind_named(const std::string& name) {
    using enum Setting::Kind;
    return name == "switch"    ? on_off
           : name == "slider"  ? slider
           : name == "list"    ? list
           : name == "text"    ? text
           : name == "action"  ? action
           : name == "submenu" ? submenu
                               : info;
}

static Setting read(const json& entry, const Setting* around) {
    Setting out;
    out.same = entry.value("same", false) && around;
    out.entry = entry;
    if (out.same) {
        // The same row, but what it says beside its switch is on the page already.
        out.entry = around->entry;
        for (const char* key : {"inside", "shows"}) out.entry.erase(key);
    }
    out.name = entry.at("name");
    out.kind = kind_named(field(out.entry, "kind", ""));
    out.label = entry.at("label");
    out.help = entry.at("help");
    out.page = around ? around->page : field(entry, "page", "");
    out.group = field(entry, "group", "");
    out.tab = field(entry, "tab", "");
    if (!out.same)
        for (const json& one : field(entry, "inside")) out.inside.push_back(read(one, &out));
    return out;
}

static std::vector<Setting> read_all() {
    std::vector<Setting> out;
    try {
        std::ifstream file(paths::share("settings.json"));
        for (const json& entry : json::parse(file))
            if (entry.contains("page")) out.push_back(read(entry, nullptr));
    } catch (const json::exception& problem) {
        log_error(std::string("The list of settings can't be read: ") + problem.what());
        out.clear();
    }
    return out;
}

const std::vector<Setting>& all_settings() {
    static const std::vector<Setting> all = read_all();
    return all;
}

static const Setting* find(const std::vector<Setting>& in, const std::string& name) {
    for (const Setting& one : in) {
        if (one.name == name) return &one;
        if (const Setting* inside = find(one.inside, name)) return inside;
    }
    return nullptr;
}

const Setting* setting_named(const std::string& name) {
    return find(all_settings(), name);
}

const Setting* setting_around(const Setting& setting) {
    for (const Setting& one : all_settings())
        for (const Setting& inside : one.inside)
            if (&inside == &setting) return &one;
    return nullptr;
}

bool is_built(const std::string& name) {
    const Setting* setting = setting_named(name);
    if (!setting || setting->has("hidden_until")) return false;
    const Setting* around = setting_around(*setting);
    return !around || !around->has("hidden_until");
}
}  // namespace ox
