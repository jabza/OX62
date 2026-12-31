#include "list.hpp"

#include <regex.h>

#include <algorithm>
#include <cctype>
#include <cmath>

namespace ox {
namespace {
bool has_value(const json& entry) {
    const std::string kind = entry.at("kind");
    return !entry.contains("do") &&
           (kind == "switch" || kind == "slider" || kind == "list" || kind == "text");
}

bool whole(const json& number) {
    return std::floor(number.get<double>()) == number.get<double>();
}

// A number the way a person writes it: 5 and 0.5, not 5.0 or 0.500000.
std::string written(const json& number) {
    return whole(number) ? std::to_string(static_cast<int64_t>(number.get<double>())) : number.dump();
}

json check_number(const json& entry, const std::string& label, const json& value) {
    if (!value.is_number()) throw Refused(label + " has to be a number.");
    const json &min = entry.at("min"), &max = entry.at("max");
    const double v = value.get<double>();
    if (!(v >= min.get<double>() && v <= max.get<double>()))
        throw Refused(label + " goes from " + written(min) + " to " + written(max) + ".");
    if (!whole(min) || !whole(max) || !whole(entry.at("step"))) return v;
    if (!whole(value)) throw Refused(label + " has to be a whole number.");
    return static_cast<int64_t>(v);
}

json check_choice(const json& entry, const std::string& label, const json& value) {
    for (const auto& choice : entry.at("choices"))
        if (choice.at("value") == value) return choice.at("value");
    if (entry.contains("more") && value.is_string())
        if (const std::string text = plain_text(value, label, 60); fits(text, entry.at("pattern")))
            return text;
    throw Refused(label + " can't be set to that.");
}

json check_text(const json& entry, const std::string& label, const json& value) {
    const auto max = entry.at("max").get<size_t>();
    std::string text = plain_text(value, label, max);
    const std::string capitals = entry.value("case", "");
    const auto change = [&](int (*to)(int)) {
        for (char& c : text) c = static_cast<char>(to(static_cast<unsigned char>(c)));
    };
    if (capitals == "upper") change(std::toupper);
    if (capitals == "lower") change(std::tolower);
    if (letters(text) < entry.at("min").get<size_t>())
        throw Refused(label + " needs at least " + written(entry.at("min")) + " letters.");
    if (entry.contains("pattern") && !fits(text, entry["pattern"]))
        throw Refused(label + " isn't right. " + entry.at("help").get<std::string>() + ".");
    return text;
}

// The radio itself has to be able to tune to what comes out of the box.
void check_transverters(const json& values) {
    struct Range {
        int64_t from, to;
    };
    std::vector<Range> used;
    for (const std::string which : {"transverter.1.", "transverter.2."}) {
        if (!values.value(which + "on", false)) continue;
        const int64_t from = values.at(which + "from_hz"), to = values.at(which + "to_hz"),
                      shift = values.at(which + "shift_hz");
        if (!from || !to || !shift) throw Refused("Fill in From, To and Shift first.");
        if (from >= to) throw Refused("From has to be lower than To.");
        if (from - shift < 100'000 || to - shift > 55'000'000)
            throw Refused("The radio itself can't tune there.");
        used.push_back({from, to});
    }
    if (used.size() == 2 && used[0].from <= used[1].to && used[1].from <= used[0].to)
        throw Refused("The two overlap.");
}
}  // namespace

bool fits(const std::string& text, const std::string& pattern) {
    struct Pattern {
        regex_t compiled;
        explicit Pattern(const std::string& p) {
            if (regcomp(&compiled, ("^(" + p + ")$").c_str(), REG_EXTENDED | REG_NOSUB))
                throw std::logic_error("Not a pattern: " + p);
        }
        ~Pattern() { regfree(&compiled); }
    };
    static std::map<std::string, Pattern> all;  // there are about 30
    return regexec(&all.try_emplace(pattern, pattern).first->second.compiled, text.c_str(), 0, nullptr, 0) ==
           0;
}

List::List(const json& file) {
    take(file);
}

void List::take(const json& entries) {
    for (const auto& entry : entries) {
        if (entry.contains("inside")) take(entry["inside"]);
        if (entry.value("same", false) || !has_value(entry)) continue;
        const std::string name = entry.at("name");
        if (!all_.emplace(name, entry).second) throw std::runtime_error("Settings has " + name + " twice");
        // A start value that isn't allowed would be refused the day somebody puts it back.
        if (!secret(name) && check(name, entry.at("start")) != entry.at("start"))
            throw std::runtime_error(name + " starts wrong");
    }
}

const json& List::at(const std::string& name) const {
    const auto it = all_.find(name);
    if (it == all_.end())
        throw Refused(name.empty() ? "A setting has a name." : "There's no setting called " + name + ".");
    return it->second;
}

json List::check(const std::string& name, const json& value) const {
    const json& entry = at(name);
    const std::string kind = entry.at("kind"), label = entry.at("label");
    if (kind == "switch") {
        if (!value.is_boolean()) throw Refused(label + " is either on or off.");
        return value;
    }
    if (kind == "list") return check_choice(entry, label, value);
    if (kind == "slider" || entry.value("entry", "") == "frequency") return check_number(entry, label, value);
    return check_text(entry, label, value);
}

void List::check_together(const json& values, const json& changed) const {
    bool transverter = false;
    for (const auto& [name, value] : changed.items()) {
        transverter |= name.starts_with("transverter.");
        // A filter's two edges: whichever of them changes, the low one stays a step below the high one.
        for (const auto& low : {name, name.substr(0, name.rfind('.')) + ".low_hz"}) {
            const auto it = all_.find(low);
            if (it == all_.end() || !it->second.contains("below")) continue;
            const json& high = values.at(it->second["below"].get<std::string>());
            if (values.at(low).get<double>() + it->second["step"].get<double>() > high.get<double>())
                throw Refused("The low edge has to stay below the high edge.");
        }
    }
    if (transverter) check_transverters(values);
}
}  // namespace ox
