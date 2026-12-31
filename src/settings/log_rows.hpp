#pragma once
// What Contacts and Heard have in common: which rows are asked for, and where a station is.
#include <functional>
#include <string>
#include <vector>

#include "db.hpp"

namespace ox {
// The end of an SQL question, with what goes in it.
struct Where {
    std::string sql = " WHERE 1";
    json values = json::array();
    void add(const std::string& condition, const json& value) {
        sql += " AND " + condition;
        values.push_back(value);
    }
};
// By search, band, country, since and until. `time` and `country` are the columns.
Where where(const json& which, const std::string& time, const std::string& country,
            const std::vector<std::string>& searched);

// One page of a list, the newest first: {total, offset, NAME: rows}. With `around` it's the page that has the
// row with that id, or the ones from about that time when it isn't in the list.
json page_of(Db& db, const std::string& columns, const std::string& table, Where w, const std::string& time,
             const json& which);

// The number when it's one that can be right, else null.
json number_or_none(const json& entry, const char* name, double min, double max);
void add_km(json& row, const std::string& from_grid, const std::string& to_grid);
// Lines that a person typed, at most 500, saved in one go. `check` makes a row of one or is Refused, and
// `save` answers {id}, or {already, why} for one that's there. The answer has a line for each: that, or
// {why}, and the country when another entry with that callsign has one already. With only_check nothing is
// saved yet.
json write_lines(Db& db, const json& given, bool only_check, const std::function<json(const json&)>& check,
                 const std::function<json(const json&)>& save);

int64_t minute_of(int64_t at);  // when that minute began, also long ago
std::string joined(const std::vector<std::string>& names, const std::string& between);

// By its grid square, else where lat and lon already say, in the middle of its country.
void put_on_map(json& row);
}  // namespace ox
