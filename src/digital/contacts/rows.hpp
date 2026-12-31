#pragma once
// The list of what was read in FT8, FT4 and FT2 on this frequency, with our own messages in it.
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "common/bus.hpp"
#include "digital/reader.hpp"
#include "known.hpp"
#include "order.hpp"

namespace ox::digital::contacts {
// Where a station is, for the list and the map.
struct Placed {
    std::string grid;
    json lat, lon, by, km;  // null when it isn't known
};
// From its grid square, or else its country. my_grid may be empty, and then there is no distance.
Placed place(const std::string& grid, const std::optional<Known>& known, const std::string& my_grid);
// What a row says of who sent it: grid, country, flag, lat, lon, placed_by, km and tag.
json about(const std::string& grid, const std::optional<Known>& known, const std::string& my_grid);

class Rows {
public:
    struct Entry {
        int64_t id;
        Heard message;
        std::string text;
        Said said;  // the part of the message that is for us, or the first
        float late_s, hz;
        bool yours;
    };
    // Who is answered when a row is pressed, and which message of theirs decides how.
    struct Choice {
        std::string call;
        Heard message;
    };

    void clear() { rows_.clear(), grids_.clear(); }
    const Entry& add(const Row& row, const std::string& me);
    void add_ours(const std::string& text, double turn, float hz);
    void drop_old(double now);

    const Entry* find(int64_t id) const;
    int64_t last() const { return next_ - 1; }
    Choice choice(const Entry& pressed, const std::string& me) const;  // of one that has a callsign
    std::string grid_of(const std::string& call) const;                // the last one they sent, or empty
    std::vector<std::string> calls() const;
    // Whether anybody was heard here since then.
    bool anybody_at(float hz, float width_hz, double since) const;
    json look(const Order::Knows& knows, const std::string& me, const std::string& my_grid) const;

private:
    void push(Entry e);
    std::deque<Entry> rows_;                    // oldest first
    std::map<std::string, std::string> grids_;  // by base callsign
    int64_t next_ = 1;                          // never used again, also on another band
};
}  // namespace ox::digital::contacts
