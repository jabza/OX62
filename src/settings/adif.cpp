// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/adif.c: Copyright (c) 2024 Georgy Dyuldin aka R2RFE

#include "adif.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>
#include <utility>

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

constexpr size_t longest_value = 1'000'000;  // no field is, so that's a number gone wrong

struct Tag {
    enum { none, ok, broken, cut } found = none;  // cut: the rest of it is in the next part of the file
    std::string name;                             // in capitals
    std::string type;                             // a letter, or nothing
    std::string_view value;                       // empty for <EOR> and <EOH>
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
// record it's in. more: bytes of the file that aren't here yet. From OpenX6X00's src/adif.c, tag_parse().
Tag tag_at(std::string_view file, size_t at, size_t more) {
    Tag tag;
    constexpr size_t longest_tag = 100;
    // Not looked for any further on, or a file of nothing but "<" would take hours.
    const size_t length_of_tag = file.substr(at, longest_tag + 1).find('>');
    if (length_of_tag == std::string_view::npos) {
        if (more && file.size() - at <= longest_tag) tag.found = Tag::cut;
        return tag;
    }
    const size_t close = at + length_of_tag;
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
        length = std::min(longest_value + 1, length * 10 + static_cast<size_t>(inside[i] - '0'));
    if (i == colon + 1) return tag;
    if (i + 1 < inside.size() && inside[i] == ':') tag.type = capitals(std::string(inside.substr(i + 1, 1)));
    const size_t here = file.size() - tag.next;
    if (length > longest_value || length > here + more) {
        tag.found = Tag::broken;
        return tag;
    }
    // A letter can be four bytes, and what comes after it has to be seen too.
    if (more && length * 4 >= here) {
        tag.found = Tag::cut;
        return tag;
    }
    tag.found = Tag::ok;
    tag.value = file.substr(tag.next, length_of_value(file.substr(tag.next), length));
    tag.next += tag.value.size();
    return tag;
}

// As strict as whoever writes it out as JSON later: no letter in more bytes than it needs, no half of a pair,
// none after U+10FFFF.
bool is_utf8(std::string_view text) {
    for (size_t i = 0; i < text.size();) {
        const auto byte = [&](size_t k) -> unsigned { return static_cast<unsigned char>(text[i + k]); };
        const size_t length = byte(0) < 0x80 ? 1 : byte(0) < 0xe0 ? 2 : byte(0) < 0xf0 ? 3 : 4;
        if ((length > 1 && byte(0) < 0xc2) || byte(0) > 0xf4 || i + length > text.size()) return false;
        for (size_t k = 1; k < length; ++k)
            if ((byte(k) & 0xc0) != 0x80) return false;
        if (length > 2) {
            const unsigned begins = byte(0) << 8 | byte(1);
            if ((begins >= 0xe000 && begins < 0xe0a0) || (begins >= 0xeda0 && begins < 0xee00) ||
                (begins >= 0xf000 && begins < 0xf090) || begins >= 0xf490)
                return false;
        }
        i += length;
    }
    return true;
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

std::string adif_file(const json& contacts, const OwnFields& own, int64_t now, Part part) {
    std::string all;
    std::set<std::string> there;
    for (const auto& c : contacts) {
        all += record(c);
        for (const auto& [name, value] : c.at("fields").items()) there.insert(name);
    }
    if (part == Part::next) return all;
    const Written at = written(now);
    // The first character must not be a "<", which would mean that there's nothing before the contacts.
    std::string out = "Contacts from OX62\n";
    put(out, "ADIF_VER", "3.1.8");
    put(out, "PROGRAMID", "OX62");
    put(out, "CREATED_TIMESTAMP", at.date + " " + at.time);
    int n = 0;
    for (const auto& [name, words] : own)
        if (words.size() > 2 && (part == Part::first || there.contains(name)))
            out += "<USERDEF" + std::to_string(++n) + ":" + std::to_string(words.size() - 2) + ":" +
                   words.substr(0, 1) + ">" + words.substr(2) + " ";
    return out + "<EOH>\n" + all;
}

AdifLog read_adif(std::string_view file) {
    AdifReader reader;
    reader.read(file, 0);
    return std::move(reader.log);
}

size_t AdifReader::read(std::string_view part, size_t more) {
    log = {};
    const size_t mark = !std::exchange(begun_, true) && part.starts_with("\xef\xbb\xbf") ? 3 : 0;
    bool broken = torn_;
    std::map<std::string, std::string> fields;
    size_t complete = 0;  // up to here
    const auto end_record = [&] {
        try {
            if (broken) throw Refused("Cut off.");
            log.contacts.push_back(contact_from_log(fields));
        } catch (const Refused&) {
            ++log.unreadable;
        }
        fields.clear();
        broken = torn_ = false;
    };
    for (size_t at = part.find('<', mark); at != std::string_view::npos;) {
        const Tag tag = tag_at(part, at, more);
        if (tag.found == Tag::cut) break;
        broken |= tag.found == Tag::broken;
        if (tag.found == Tag::ok) {
            if (tag.name == "EOH") {  // what came before wasn't a contact
                fields.clear();
                broken = torn_ = false;
                complete = tag.next;
            } else if (tag.name == "EOR") {
                end_record();
                complete = tag.next;
            } else if (tag.name.starts_with("USERDEF")) {
                // "MY_POWER,{LOW,HIGH}": the name, and what may be in it.
                const std::string words = tidy(tag.value);
                const std::string name = capitals(words.substr(0, words.find(',')));
                if (is_field_name(name)) log.own[name] = (tag.type.empty() ? "S" : tag.type) + " " + words;
            } else if (!tag.value.empty()) {
                fields[tag.name] = tidy(tag.value);
            }
        }
        at = part.find('<', tag.found == Tag::ok ? tag.next : at + 1);
    }
    if (more && complete) return complete;
    if (broken || !fields.empty()) {
        if (more)
            torn_ = true;  // no contact is as long as this. So it goes on with the next one
        else
            ++log.unreadable;  // the file was cut off here
    }
    return part.size();
}
}  // namespace ox
