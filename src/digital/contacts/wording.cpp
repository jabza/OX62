#include "wording.hpp"

#include <algorithm>
#include <cctype>

#include "common/bus.hpp"

namespace ox::digital::contacts {
namespace {
constexpr size_t longest = 200;

void replace_all(std::string& text, const std::string& what, const std::string& with) {
    for (size_t at = 0; (at = text.find(what, at)) != std::string::npos; at += with.size())
        text.replace(at, what.size(), with);
}

struct Piece {
    std::string before;  // ", " or " - " between it and the last one
    std::string text;
};

std::vector<Piece> pieces_of(const std::string& wording) {
    std::vector<Piece> pieces{{"", ""}};
    for (size_t at = 0; at < wording.size();) {
        const std::string rest = wording.substr(at, 3);
        const bool hyphen = rest == " - ", comma = rest.substr(0, 2) == ", ";
        if (hyphen || comma) {
            pieces.push_back({hyphen ? " - " : ", ", ""});
            at += hyphen ? 3 : 2;
        } else {
            pieces.back().text += wording[at++];
        }
    }
    return pieces;
}
}  // namespace

const std::vector<std::string>& typed_messages() {
    static const std::vector<std::string> names{"cq", "answer", "report", "goodbye"};
    return names;
}

std::string usual_wording(const std::string& name) {
    if (name == "cq") return "CQ CQ CQ de {MY} {MY} {MY} pse k";
    if (name == "answer") return "{TO} {TO} de {MY} {MY} {MY} kn";
    if (name == "report")
        return "{TO} de {MY} - tnx for the call, ur rst {RST} {RST}, loc {GRID}, name {NAME} - {TO} de {MY} "
               "kn";
    if (name == "goodbye") return "{TO} de {MY} - tnx fer qso, 73 es gl - {TO} de {MY} sk";
    throw Refused("There is no message with that name.");
}

std::string filled(const std::string& wording, const Fill& fill, bool capitals) {
    std::string text, between;
    for (const Piece& p : pieces_of(wording)) {
        const auto missing = [&](const char* what, const std::string& value) {
            return value.empty() && p.text.find(what) != std::string::npos;
        };
        if (between != " - ") between = p.before;
        if (missing("{GRID}", fill.grid) || missing("{NAME}", fill.name)) continue;
        text += (text.empty() ? "" : between) + p.text;
        between.clear();
    }
    replace_all(text, "{MY}", fill.my);
    replace_all(text, "{TO}", fill.to);
    replace_all(text, "{RST}", fill.rst);
    replace_all(text, "{GRID}", fill.grid);
    replace_all(text, "{NAME}", fill.name);
    if (!capitals) return text;
    replace_all(text, " - ", " ");
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::toupper(c); });
    return text;
}

bool needs_their_call(const std::string& wording) {
    return wording.find("{TO}") != std::string::npos;
}

std::string one_line(const std::string& typed) {
    std::string line;
    for (const char c : typed) line += static_cast<unsigned char>(c) < ' ' ? ' ' : c;
    const size_t first = line.find_first_not_of(' ');
    if (first == std::string::npos) return "";
    line = line.substr(first, line.find_last_not_of(' ') - first + 1);
    if (line.size() > longest) throw Refused("One message has at most 200 characters.");
    return line;
}

const std::vector<std::string>& js8_messages() {
    static const std::vector<std::string> names{"snr", "snr?", "grid?", "hearing?", "agn?", "rr", "73"};
    return names;
}

std::string js8_text(const std::string& name, const std::string& to, const std::string& report) {
    const auto& all = js8_messages();
    if (std::find(all.begin(), all.end(), name) == all.end())
        throw Refused("There is no message with that name.");
    std::string text = to + " " + name;
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::toupper(c); });
    return name == "snr" ? text + " " + report : text;
}

std::string likely_after(const std::string& name) {
    if (name == "cq" || name == "answer") return "report";
    if (name == "report") return "goodbye";
    return "cq";
}
}  // namespace ox::digital::contacts
