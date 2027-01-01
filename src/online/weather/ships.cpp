#include "ships.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../hostile.hpp"

namespace ox::online::weather {
namespace {
constexpr double same_s = 72 * 3600, kept_s = 3 * 86400;
constexpr size_t most = 200, longest = 8000;

// The text as it came: its lines are part of it, and nothing in it but letters, figures and signs.
std::string lines_of(const json& from, const char* field) {
    const auto it = from.find(field);
    if (it == from.end() || !it->is_string()) return "";
    std::string text = it->get<std::string>().substr(0, longest);
    std::erase_if(text, [](char c) { return c != '\n' && (c < ' ' || c > '~'); });
    return text;
}

bool is_the_same(const json& a, const json& b) {
    for (const char* field : {"letter", "kind", "number", "channel_hz"})
        if (a[field] != b[field]) return false;
    if (std::abs(a["time"].get<double>() - b["time"].get<double>()) >= same_s) return false;
    // Without a letter or a number nobody knows, and 0 is for everything that is urgent.
    return (a["letter"] != "" && a["number"].is_number() && a["number"] != 0) || a["text"] == b["text"];
}

json warning_from(const json& j, int64_t channel_hz) {
    const auto number = number_of(j, "number");
    const std::string letter = text_of(j, "letter", 1);
    return {{"time", number_of(j, "time").value_or(0)},
            {"kind", text_of(j, "kind", 20)},
            {"letter", letter},
            // Which station a letter is depends on the sea, and there is no list of them yet.
            {"station", letter.empty() ? "" : "Station " + letter},
            {"number", number && *number >= 0 && *number <= 99 ? json(static_cast<int>(*number)) : json()},
            {"text", lines_of(j, "text")},
            {"missing", static_cast<int>(std::clamp(number_of(j, "missing").value_or(0), 0.0, 1e4))},
            {"complete", is_true(j, "complete")},
            {"channel_hz", channel_hz}};
}

bool is_better(const json& a, const json& b) {
    if (a["complete"] != b["complete"]) return a["complete"];
    return a["missing"] < b["missing"];
}
}  // namespace

bool Ships::take(const json& warnings, int64_t channel_hz) {
    if (!warnings.is_array()) return false;
    bool anything = false;
    for (const json& one : warnings) {
        json w = warning_from(one, channel_hz);
        if (w["text"] == "" || w["time"] <= 0) continue;
        // Digital's list has the earlier ones too, and maybe from another channel.
        const auto there = std::find_if(all_.begin(), all_.end(), [&](const json& b) {
            return (b["time"] == w["time"] && b["text"] == w["text"]) || is_the_same(w, b);
        });
        w["opened"] = false;
        w["id"] = id_ + 1;
        if (there != all_.end()) {
            if (!is_better(w, *there)) continue;
            w["opened"] = (*there)["opened"];
            w["id"] = (*there)["id"];
            w["channel_hz"] = (*there)["channel_hz"];
            all_.erase(there);
        } else {
            ++id_;
        }
        const auto before =
            std::find_if(all_.begin(), all_.end(), [&](const json& b) { return b["time"] <= w["time"]; });
        all_.insert(before, std::move(w));
        if (all_.size() > most) all_.erase(all_.size() - 1);
        anything = true;
    }
    return anything;
}

bool Ships::opened(int id) {
    for (json& w : all_)
        if (w["id"] == id) return !std::exchange(w["opened"], true).get<bool>();
    return false;
}

bool Ships::drop_old(double now) {
    bool any = false;
    while (!all_.empty() && all_.back()["time"] < now - kept_s) {
        all_.erase(all_.size() - 1);
        any = true;
    }
    return any;
}

json Ships::list() const {
    return all_;
}

void Ships::bring_back(const json& kept) {
    if (!kept.is_array()) return;
    for (const json& j : kept) {
        json w = warning_from(j, static_cast<int64_t>(number_of(j, "channel_hz").value_or(0)));
        w["opened"] = is_true(j, "opened");
        w["id"] = static_cast<int>(number_of(j, "id").value_or(0));
        if (w["id"] <= 0 || w["text"] == "" || all_.size() >= most) continue;
        id_ = std::max(id_, w["id"].get<int>());
        all_.push_back(std::move(w));
    }
}
}  // namespace ox::online::weather
