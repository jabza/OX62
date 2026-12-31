// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/adif.c: Copyright (c) 2024 Georgy Dyuldin aka R2RFE

#include "adif.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "contact.hpp"
#include "log_words.hpp"

namespace ox {
namespace {
// ---- Writing

// ADIF's ordinary fields hold plain ASCII only, so an accent goes and the letter stays.
std::string ascii(const std::string& text) {
    static const std::string plain =
        "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"
        "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTt"
        "TtTt"
        "UuUuUuUuUuUuWwYyYZzZzZzs";
    std::string out;
    for (size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) {
            const bool line_end = c == '\r' || c == '\n';
            out += (c < 0x20 && !line_end) || c == 0x7f ? ' ' : text[i];
            ++i;
            continue;
        }
        // U+00C0 to U+017F are two bytes, beginning with C3, C4 or C5.
        const auto next = static_cast<unsigned char>(i + 1 < text.size() ? text[i + 1] : 0);
        out += c >= 0xc3 && c <= 0xc5 ? plain[static_cast<size_t>((c - 0xc3) * 64 + (next & 0x3f))] : '?';
        do ++i;
        while (i < text.size() && (text[i] & 0xc0) == 0x80);
    }
    return out;
}

void put(std::string& out, const std::string& name, const std::string& value) {
    const std::string text = ascii(value);
    if (!text.empty()) out += "<" + name + ":" + std::to_string(text.size()) + ">" + text + " ";
}

std::string record(const json& c) {
    std::string out;
    for (const auto& name : contact_fields()) put(out, capitals(name), c.at(name));
    for (const auto& [name, value] : c.at("fields").items()) put(out, name, value);
    return out + "<EOR>\n";
}

// ---- Reading

struct Tag {
    enum { none, ok, broken } found = none;
    std::string name;        // in capitals
    std::string type;        // a letter, or nothing
    std::string_view value;  // empty for <EOR> and <EOH>
    size_t next = 0;
};

// Some programs count letters where ADIF says bytes. Right is the way after which the file goes on.
size_t length_of_value(std::string_view rest, size_t said) {
    const auto goes_on = [&](size_t at) {
        return at == rest.size() || std::string_view(" \t\r\n<").find(rest[at]) != std::string_view::npos;
    };
    size_t end = 0;
    for (size_t letter = 0; letter < said && end < rest.size(); ++letter) {
        do ++end;
        while (end < rest.size() && (rest[end] & 0xc0) == 0x80);
    }
    return !goes_on(said) && goes_on(end) ? end : said;
}

// One <NAME:LENGTH:TYPE>value. A length that runs past the end of the file makes it broken, and with it the
// record it's in. From OpenX6X00's src/adif.c, tag_parse().
Tag tag_at(std::string_view file, size_t at) {
    Tag tag;
    const size_t close = file.find('>', at);
    if (close == std::string_view::npos || close - at > 100) return tag;
    const std::string_view inside = file.substr(at + 1, close - at - 1);
    const size_t colon = inside.find(':');
    tag.name = capitals(std::string(inside.substr(0, colon)));
    tag.next = close + 1;
    if (colon == std::string_view::npos) {
        if (tag.name == "EOR" || tag.name == "EOH") tag.found = Tag::ok;
        return tag;
    }
    if (!is_field_name(tag.name)) return tag;
    size_t length = 0, i = colon + 1;
    for (; i < inside.size() && inside[i] >= '0' && inside[i] <= '9'; ++i)
        length = std::min(file.size() + 1, length * 10 + static_cast<size_t>(inside[i] - '0'));
    if (i == colon + 1) return tag;
    if (i + 1 < inside.size() && inside[i] == ':') tag.type = capitals(std::string(inside.substr(i + 1, 1)));
    if (length > file.size() - tag.next) {
        tag.found = Tag::broken;
        return tag;
    }
    tag.found = Tag::ok;
    tag.value = file.substr(tag.next, length_of_value(file.substr(tag.next), length));
    tag.next += tag.value.size();
    return tag;
}

bool is_utf8(std::string_view text) {
    int more = 0;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (more ? (byte & 0xc0) != 0x80 : byte >= 0x80 && (byte < 0xc2 || byte > 0xf4)) return false;
        if (more)
            --more;
        else
            more = byte < 0xc0 ? 0 : byte < 0xe0 ? 1 : byte < 0xf0 ? 2 : 3;
    }
    return more == 0;
}

}  // namespace

bool is_field_name(const std::string& text) {
    return !text.empty() && text.front() != ' ' && text.back() != ' ' &&
           std::all_of(text.begin(), text.end(),
                       [](char c) { return c >= ' ' && c <= '~' && !std::strchr("<>,:{}", c); });
}

std::string tidy(std::string_view value) {
    const bool latin1 = !is_utf8(value);
    std::string text;
    for (const char c : value) {
        const auto byte = static_cast<unsigned char>(c);
        if (latin1 && byte >= 0x80) {
            text += static_cast<char>(0xc0 | byte >> 6);
            text += static_cast<char>(0x80 | (byte & 0x3f));
        } else {
            text += (byte < 0x20 && c != '\r' && c != '\n') || byte == 0x7f ? ' ' : c;
        }
    }
    const size_t begin = text.find_first_not_of(' ');
    return begin == std::string::npos ? "" : text.substr(begin, text.find_last_not_of(' ') - begin + 1);
}

std::string adif_file(const json& contacts, const OwnFields& own, int64_t now) {
    const Written at = written(now);
    // The first character must not be a "<", which would mean that there's nothing before the contacts.
    std::string out = "Contacts from OX62\n", all;
    put(out, "ADIF_VER", "3.1.8");
    put(out, "PROGRAMID", "OX62");
    put(out, "CREATED_TIMESTAMP", at.date + " " + at.time);
    for (const auto& c : contacts) all += record(c);
    int n = 0;
    for (const auto& [name, words] : own)
        if (words.size() > 2 && all.find("<" + name + ":") != std::string::npos)
            out += "<USERDEF" + std::to_string(++n) + ":" + std::to_string(words.size() - 2) + ":" +
                   words.substr(0, 1) + ">" + words.substr(2) + " ";
    return out + "<EOH>\n" + all;
}

AdifLog read_adif(std::string_view file) {
    AdifLog log;
    if (file.starts_with("\xef\xbb\xbf")) file.remove_prefix(3);
    bool broken = false;
    std::map<std::string, std::string> fields;
    const auto end_record = [&] {
        try {
            if (broken) throw Refused("Cut off.");
            log.contacts.push_back(contact_from_log(fields));
        } catch (const Refused&) {
            ++log.unreadable;
        }
        fields.clear();
        broken = false;
    };
    for (size_t at = file.find('<'); at != std::string_view::npos;) {
        const Tag tag = tag_at(file, at);
        broken |= tag.found == Tag::broken;
        if (tag.found == Tag::ok) {
            if (tag.name == "EOH") {  // what came before wasn't a contact
                fields.clear();
                broken = false;
            } else if (tag.name == "EOR") {
                end_record();
            } else if (tag.name.starts_with("USERDEF")) {
                // "MY_POWER,{LOW,HIGH}": the name, and what may be in it.
                const std::string words = tidy(tag.value);
                const std::string name = capitals(words.substr(0, words.find(',')));
                if (is_field_name(name)) log.own[name] = (tag.type.empty() ? "S" : tag.type) + " " + words;
            } else if (!tag.value.empty()) {
                fields[tag.name] = tidy(tag.value);
            }
        }
        at = file.find('<', tag.found == Tag::ok ? tag.next : at + 1);
    }
    if (broken || !fields.empty()) ++log.unreadable;  // the file was cut off here
    return log;
}
}  // namespace ox
