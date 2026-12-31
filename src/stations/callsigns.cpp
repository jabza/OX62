// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/dxcc.c: names no author
//   src/cb.c: names no author, taken from condoruy's CX8ANM edition

// The rules are those of OpenX6X00's src/dxcc.c and src/cb.c.
#include "callsigns.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <sstream>
#include <vector>

namespace ox::stations {
namespace {
bool is_digit(char c) {
    return c >= '0' && c <= '9';
}
bool is_letter(char c) {
    return c >= 'A' && c <= 'Z';
}

// CB callsigns, like 26AT101, begin with the number of a club or a country, which would pass for a prefix.
bool is_cb(const std::string& call) {
    const auto run = [&](size_t from, bool (*fits)(char)) {
        size_t n = 0;
        while (from + n < call.size() && fits(call[from + n])) ++n;
        return n;
    };
    const size_t club = run(0, is_digit), letters = run(club, is_letter), at = club + letters;
    if (club < 1 || club > 3 || letters < 1 || letters > 2) return false;
    if (at < call.size() && call[at] == '/') return run(at + 1, is_letter) == 2 && call.size() == at + 3;
    const size_t unit = run(at, is_digit);
    return unit >= 1 && at + unit == call.size() && (unit <= 3 || (unit == 4 && club == 1));
}

// What people add behind the slash that says nothing about the country.
bool is_ending(const std::string& part) {
    constexpr std::array endings{"P",   "M",    "A",  "B",   "R",  "T",  "J",
                                 "QRP", "QRPP", "LH", "LGT", "AE", "AG", "KT"};
    return (part.size() == 1 && is_digit(part[0])) ||
           std::find(endings.begin(), endings.end(), part) != endings.end();
}

class Lookup {
public:
    explicit Lookup(const Database& db) : prefix_(db, "SELECT entity FROM prefix WHERE prefix = ?") {}
    int64_t exactly(const std::string& call) { return entity("=" + call); }
    int64_t longest_prefix(std::string call) {
        for (; !call.empty(); call.pop_back())
            if (const int64_t e = entity(call)) return e;
        return 0;
    }
    int64_t call(const std::string& c) {
        const int64_t e = exactly(c);
        return e ? e : longest_prefix(c);
    }

private:
    int64_t entity(const std::string& key) {
        prefix_.again();
        return prefix_.bind(1, key).next() ? prefix_.number(0) : 0;
    }
    Query prefix_;
};

int64_t entity_of(const Database& db, const std::string& callsign) {
    std::string call;
    for (char c : callsign.substr(0, 32))
        if (c != '<' && c != '>' && !std::isspace(static_cast<unsigned char>(c)))
            call += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (call.size() < 2 || call.find("...") != std::string::npos) return 0;
    Lookup look(db);
    if (const int64_t e = look.exactly(call)) return e;
    if (is_cb(call)) return 0;
    std::vector<std::string> parts;
    std::istringstream in(call);
    for (std::string part; parts.size() < 3 && std::getline(in, part, '/');) {
        if (part == "MM" || part == "AM") return 0;
        if (!part.empty() && (parts.empty() || !is_ending(part))) parts.push_back(part);
    }
    if (parts.empty()) return 0;
    if (parts.size() == 1) return look.call(parts[0]);
    // "F/N0CALL" and "N0CALL/F": the shorter part says where the station is.
    const bool second = parts[1].size() < parts[0].size();
    const int64_t e = look.longest_prefix(parts[second ? 1 : 0]);
    return e ? e : look.call(parts[second ? 0 : 1]);
}
}  // namespace

std::optional<CallsignCountry> country_of(const Database& db, const std::string& callsign) {
    const int64_t entity = entity_of(db, callsign);
    if (!entity) return {};
    Query q(db, "SELECT prefix, name, iso, continent, cq, itu, lat, lon FROM entity WHERE id = ?");
    if (!q.bind(1, entity).next()) return {};
    return CallsignCountry{q.text(0),
                           q.text(1),
                           q.text(2),
                           q.text(3),
                           static_cast<int>(q.number(4)),
                           static_cast<int>(q.number(5)),
                           {q.real(6), q.real(7)}};
}
}  // namespace ox::stations
