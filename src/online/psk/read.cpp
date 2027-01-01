#include "read.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

#include "../hostile.hpp"
#include "common/geo.hpp"

namespace ox::online::psk {
namespace {
constexpr size_t most_rows = 1000, most_fields = 40;
constexpr double day_s = 86400;

bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// The fields of one <receptionReport .../>, from behind its name to its end. They are all letters, digits and
// a few signs, so a field with anything that XML would write as "&...;" is none of ours. They write
// frequency=14070987 without quotes in their example, so that counts too.
std::map<std::string, std::string> fields(std::string_view tag) {
    std::map<std::string, std::string> all;
    size_t at = 0;
    while (at < tag.size() && all.size() < most_fields) {
        while (at < tag.size() && is_space(tag[at])) ++at;
        const size_t equals = tag.find('=', at);
        if (equals == std::string_view::npos) break;
        const std::string name(tag.substr(at, std::min<size_t>(equals - at, 40)));
        at = equals + 1;
        const bool quoted = at < tag.size() && (tag[at] == '"' || tag[at] == '\'');
        size_t end = quoted ? tag.find(tag[at], at + 1) : at;
        if (quoted) ++at;
        if (!quoted)
            while (end < tag.size() && !is_space(tag[end]) && tag[end] != '/') ++end;
        if (end == std::string_view::npos) break;
        const std::string value = clean(tag.substr(at, std::min<size_t>(end - at, 60)), 40);
        if (value.find('&') == std::string::npos) all[name] = value;
        at = end + quoted;
    }
    return all;
}

std::optional<double> number(const std::string& text) {
    char* end = nullptr;
    const double n = std::strtod(text.c_str(), &end);
    if (text.empty() || *end || !std::isfinite(n)) return {};
    return n;
}

// The end of this tag. A ">" inside quotes doesn't end it.
size_t end_of_tag(std::string_view body, size_t from) {
    char quote = 0;
    for (size_t i = from; i < body.size(); ++i) {
        if (quote) {
            if (body[i] == quote) quote = 0;
        } else if (body[i] == '"' || body[i] == '\'') {
            quote = body[i];
        } else if (body[i] == '>') {
            return i;
        }
    }
    return std::string_view::npos;
}
}  // namespace

std::optional<std::vector<HearsMe>> read_hears_me(std::string_view body, const std::string& of, double now) {
    constexpr std::string_view root = "<receptionReports", row = "<receptionReport ";
    if (body.find(root) == std::string_view::npos ||
        body.find("</receptionReports>") == std::string_view::npos)
        return {};
    std::map<std::pair<std::string, int64_t>, HearsMe> newest;
    size_t at = 0;
    for (size_t n = 0; n < most_rows && (at = body.find(row, at)) != std::string_view::npos; ++n) {
        at += row.size();
        const size_t end = end_of_tag(body, at);
        if (end == std::string_view::npos) break;
        auto f = fields(body.substr(at, end - at));
        at = end;
        const auto hz = number(f["frequency"]), time = number(f["flowStartSeconds"]), snr = number(f["sNR"]);
        HearsMe h{f["receiverCallsign"], f["receiverLocator"], f["mode"], 0, {}, 0};
        if (f["senderCallsign"] != of || !is_callsign(h.call) || !hz || *hz < 1e5 || *hz > 4e9 || !time)
            continue;
        if (*time < now - day_s || *time > now + 60) continue;
        h.grid = h.grid.substr(0, 6);
        if (!grid_position(h.grid)) h.grid.clear();
        h.hz = std::llround(*hz);
        h.time = *time;
        if (snr && std::abs(*snr) < 100) h.snr_db = static_cast<int>(std::lround(*snr));
        HearsMe& known = newest[{h.call, h.hz / 1'000'000}];
        if (known.time < h.time) known = std::move(h);
    }
    std::vector<HearsMe> all;
    for (auto& [key, h] : newest) all.push_back(std::move(h));
    std::stable_sort(all.begin(), all.end(),
                     [](const HearsMe& a, const HearsMe& b) { return a.time > b.time; });
    return all;
}
}  // namespace ox::online::psk
