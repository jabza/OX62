#include "contact.hpp"

#include <algorithm>
#include <cstring>

#include "../hostile.hpp"

namespace ox::online::logbook {
namespace {
// What goes to a site, with the names it has there.
const std::vector<std::string> sent_fields = {
    "call",         "qso_date",    "time_on",     "qso_date_off",
    "time_off",     "band",        "freq",        "band_rx",
    "freq_rx",      "mode",        "submode",     "rst_sent",
    "rst_rcvd",     "tx_pwr",      "name",        "qth",
    "gridsquare",   "prop_mode",   "sat_name",    "sota_ref",
    "pota_ref",     "wwff_ref",    "iota",        "sig",
    "sig_info",     "my_sig",      "my_sig_info", "station_callsign",
    "my_sota_ref",  "my_pota_ref", "my_wwff_ref", "my_iota",
    "my_gridsquare"};

constexpr size_t longest_name = 60, longest_value = 200, most_fields = 400;

std::string small(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}
std::string capitals(std::string text) {
    for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return text;
}
bool only_digits(const std::string& text) {
    return text.find_first_not_of("0123456789") == std::string::npos;
}
bool is_call(const std::string& text) {
    return text.size() >= 3 && text.size() <= 20 &&
           text.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/") == std::string::npos;
}
}  // namespace

const std::string& Contact::operator[](const std::string& name) const {
    static const std::string none;
    const auto it = fields.find(name);
    return it == fields.end() ? none : it->second;
}

Contact contact_from(const json& row) {
    Contact c;
    c.id = row.at("id");
    c.at = row.at("at");
    c.told = row.value("told", int64_t{0});
    c.reason = row.value("reason", "");
    for (const auto& [name, value] : row.items())
        if (value.is_string() && !value.get_ref<const std::string&>().empty() && name != "reason" &&
            name != "state")
            c.fields[name] = value;
    return c;
}

std::string adif_field(const std::string& name, const std::string& value) {
    const bool plain = std::all_of(value.begin(), value.end(), [](char c) { return c >= ' ' && c <= '~'; });
    if (value.empty() || !plain) return "";
    return "<" + capitals(name) + ":" + std::to_string(value.size()) + ">" + value + " ";
}

std::string adif_record(const Contact& contact) {
    std::string out;
    for (const auto& name : sent_fields) out += adif_field(name, contact[name]);
    return out + "<EOR>\n";
}

// ---- Reading

AdifFile::AdifFile(std::string text) : text_(std::move(text)) {
    for (std::string name, value; !has_top_ && tag(name, value) && name != "eor";) {
        has_top_ = name == "eoh";
        if (!has_top_ && top_.size() < most_fields) top_[name] = value;
    }
    if (has_top_) return;
    at_ = 0;  // it begins with the contacts
    top_.clear();
}

// The next <NAME:LENGTH:TYPE>value. false at the end, and when a length leads past it.
bool AdifFile::tag(std::string& name, std::string& value) {
    for (;;) {
        const size_t begin = text_.find('<', at_);
        if (begin == std::string::npos) return at_ = text_.size(), false;
        at_ = begin + 1;
        // Not looked for any further on, or a file of nothing but "<" would take hours.
        const std::string_view near = std::string_view(text_).substr(begin, longest_name + 1);
        const size_t length_of_name = near.find('>');
        if (length_of_name == std::string_view::npos) continue;
        const size_t end = begin + length_of_name;
        const std::string inside(near.substr(1, length_of_name - 1));
        const size_t colon = inside.find(':');
        name = small(inside.substr(0, colon));
        value.clear();
        if (name == "eor" || name == "eoh") return at_ = end + 1, true;
        if (colon == std::string::npos) continue;
        const std::string length = inside.substr(colon + 1, inside.find(':', colon + 1) - colon - 1);
        if (length.empty() || length.size() > 9 || !only_digits(length)) continue;
        const size_t n = std::stoul(length);
        if (n > text_.size() - end - 1) return at_ = text_.size(), false;
        value = clean(std::string_view(text_).substr(end + 1, n), longest_value);
        at_ = end + 1 + n;
        return true;
    }
}

std::optional<Fields> AdifFile::next() {
    Fields fields;
    for (std::string name, value; tag(name, value);) {
        if (name == "eor") {
            if (fields.empty()) continue;
            return fields;
        }
        if (name == "eoh") fields.clear();
        if (!value.empty() && fields.size() < most_fields) fields[name] = value;
    }
    return {};  // what has no <EOR> was cut off
}

std::string adif_day(const std::string& text) {
    std::string day = text.substr(0, 10);
    day.erase(std::remove(day.begin(), day.end(), '-'), day.end());
    day.resize(std::min<size_t>(day.size(), 8));
    if (day.size() != 8 || !only_digits(day)) return "";
    const std::string iso = day.substr(0, 4) + "-" + day.substr(4, 2) + "-" + day.substr(6);
    return utc_of(iso + "T00:00:00Z") ? day : "";
}

std::optional<Confirmed> confirmed_from(const Fields& fields, const std::vector<std::string>& on) {
    const auto said = [&](const char* name) {
        const auto it = fields.find(name);
        return it == fields.end() ? std::string() : it->second;
    };
    Confirmed c{capitals(said("call")),
                small(said("band")),
                capitals(said("mode")),
                capitals(said("submode")),
                adif_day(said("qso_date")),
                said("time_on").substr(0, 4),
                ""};
    for (const std::string& name : on)
        if (c.on.empty()) c.on = adif_day(said(name.c_str()));
    const bool right = is_call(c.call) && !c.band.empty() && c.band.size() <= 8 && !c.date.empty() &&
                       c.time.size() == 4 && only_digits(c.time) &&
                       utc_of(c.date.substr(0, 4) + "-" + c.date.substr(4, 2) + "-" + c.date.substr(6) + "T" +
                              c.time.substr(0, 2) + ":" + c.time.substr(2) + ":00Z");
    if (!right) return {};
    return c;
}

json to_json(const Confirmed& c) {
    return {{"call", c.call},     {"band", c.band},    {"mode", c.mode}, {"submode", c.submode},
            {"qso_date", c.date}, {"time_on", c.time}, {"date", c.on}};
}
}  // namespace ox::online::logbook
