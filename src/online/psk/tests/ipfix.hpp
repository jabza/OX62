#pragma once
// Reads a packet the way PSK Reporter does, by what the packet itself says about its fields. Nothing of how
// it was written is used here.
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"

namespace ox::online::psk {
using Record = std::map<int, std::string>;  // by the number of the field. Numbers as text
struct Packet {
    uint32_t time = 0, sequence = 0, id = 0;
    bool descriptors = false;
    std::vector<Record> receivers, senders;
};
// Known from packets before: what each kind of record consists of, a field and its length.
using Known = std::map<int, std::vector<std::pair<int, int>>>;

struct Bytes {
    const std::string& b;
    size_t at, end;
    uint64_t number(int n) {
        uint64_t v = 0;
        for (int i = 0; i < n; ++i) v = v << 8 | (CHECK(at < end) ? static_cast<uint8_t>(b[at++]) : 0);
        return v;
    }
};

inline std::optional<Packet> read_packet(const std::string& b, Known& known) {
    Bytes r{b, 0, b.size()};
    Packet p;
    CHECK_EQ(r.number(2), 10u);
    CHECK_EQ(r.number(2), b.size());
    p.time = static_cast<uint32_t>(r.number(4));
    p.sequence = static_cast<uint32_t>(r.number(4));
    p.id = static_cast<uint32_t>(r.number(4));
    while (r.at < b.size()) {
        const size_t from = r.at;
        const int what = static_cast<int>(r.number(2));
        const auto size = r.number(2);
        if (!CHECK(size >= 4 && size % 4 == 0 && from + size <= b.size())) return {};
        Bytes set{b, r.at, from + size};
        r.at = from + size;
        if (what == 2 || what == 3) {
            p.descriptors = true;
            const int kind = static_cast<int>(set.number(2));
            const auto fields = set.number(2);
            if (what == 3) set.number(2);
            known[kind].clear();
            for (uint64_t f = 0; f < fields; ++f) {
                const int field = static_cast<int>(set.number(2)), length = static_cast<int>(set.number(2));
                if (field & 0x8000) CHECK_EQ(set.number(4), 30351u);
                known[kind].push_back({field & 0x7fff, length});
            }
            CHECK(set.end - set.at < 4);
            continue;
        }
        if (!CHECK(known.contains(what))) return {};
        while (set.end - set.at >= 4) {
            Record record;
            for (const auto& [field, length] : known[what]) {
                if (length != 0xffff) {
                    const uint64_t n = set.number(length);
                    record[field] =
                        std::to_string(field == 6 ? static_cast<int8_t>(n) : static_cast<int64_t>(n));
                    continue;
                }
                const size_t letters = set.number(1);
                if (!CHECK(set.at + letters <= set.end)) return {};
                record[field] = b.substr(set.at, letters);
                set.at += letters;
            }
            (what == 0x9992 ? p.receivers : p.senders).push_back(record);
        }
    }
    return p;
}
}  // namespace ox::online::psk
