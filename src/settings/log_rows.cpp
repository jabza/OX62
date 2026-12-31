#include "log_rows.hpp"

#include <algorithm>
#include <cmath>

#include "common/geo.hpp"

namespace ox {
Where where(const json& which, const std::string& time, const std::string& country,
            const std::vector<std::string>& searched) {
    Where w;
    if (const std::string words = which.value("search", ""); !words.empty()) {
        std::string like = "%", any;
        for (const char c : words) {
            if (c == '%' || c == '_' || c == '\\') like += '\\';
            like += c;
        }
        like += '%';
        for (const auto& column : searched) {
            any += (any.empty() ? "" : " OR ") + column + " LIKE ? ESCAPE '\\'";
            w.values.push_back(like);
        }
        w.sql += " AND (" + any + ")";
    }
    if (const std::string band = which.value("band", ""); !band.empty()) w.add("band=?", band);
    if (const std::string name = which.value("country", ""); !name.empty()) w.add(country + "=?", name);
    if (which.contains("since")) w.add(time + ">=?", which["since"].get<int64_t>());
    if (which.contains("until")) w.add(time + "<?", which["until"].get<int64_t>());
    return w;
}

json page_of(Db& db, const std::string& columns, const std::string& table, Where w, const std::string& time,
             const json& which) {
    const auto count = [&](const Where& those) -> int64_t {
        return db.row("SELECT count(*) AS n FROM " + table + those.sql, those.values)["n"];
    };
    const auto limit = std::clamp<int64_t>(which.value("limit", int64_t{100}), 0, 1000);
    auto offset = std::max<int64_t>(which.value("offset", int64_t{0}), 0);
    if (const auto id = which.value("around", int64_t{0}); id) {
        const json row = db.row("SELECT " + time + " AS time FROM " + table + " WHERE id=?", {id});
        Where newer = w;
        newer.sql += " AND (" + time + ">? OR (" + time + "=? AND id>?))";
        if (!row.is_null()) newer.values.insert(newer.values.end(), {row["time"], row["time"], id});
        offset = row.is_null() ? 0 : std::max<int64_t>(count(newer) - limit / 2, 0);
    }
    const int64_t total = count(w);
    w.sql += " ORDER BY " + time + " DESC, id DESC LIMIT ? OFFSET ?";
    w.values.insert(w.values.end(), {limit, offset});
    return {{"total", total},
            {"offset", offset},
            {table, db.rows("SELECT " + columns + " FROM " + table + w.sql, w.values)}};
}

static std::string known_country(Db& db, const json& call) {
    const json row = db.row(
        "SELECT entity AS country FROM contacts WHERE call=? AND entity<>'' UNION ALL "
        "SELECT country FROM heard WHERE call=? AND country<>'' LIMIT 1",
        {call, call});
    return row.is_null() ? "" : row["country"].get<std::string>();
}

json write_lines(Db& db, const json& given, bool only_check, const std::function<json(const json&)>& check,
                 const std::function<json(const json&)>& save) {
    if (!given.is_array() || given.size() > 500) throw Refused("That's more than 500 lines at once.");
    Transaction all(db);
    json answers = json::array();
    for (const auto& one : given) {
        json row;
        try {
            row = check(one);
        } catch (const json::exception&) {
            answers.push_back({{"why", "Something in this line isn't text."}});
            continue;
        } catch (const Refused& e) {
            answers.push_back({{"why", e.what()}});
            continue;
        }
        json answer = save(row);
        if (only_check) answer.erase("id");  // it has none yet
        answer["country"] = known_country(db, row["call"]);
        answers.push_back(answer);
    }
    if (!only_check) all.commit();
    return answers;
}

int64_t minute_of(int64_t at) {
    return at - (at % 60 + 60) % 60;
}

std::string joined(const std::vector<std::string>& names, const std::string& between) {
    std::string all;
    for (const auto& name : names) all += (all.empty() ? "" : between) + name;
    return all;
}

json number_or_none(const json& entry, const char* name, double min, double max) {
    if (!entry.contains(name) || !entry[name].is_number()) return {};
    const double number = entry[name];
    return number >= min && number <= max ? entry[name] : json();
}

void add_km(json& row, const std::string& from_grid, const std::string& to_grid) {
    const auto from = grid_position(from_grid), to = grid_position(to_grid);
    if (from && to) row["km"] = std::lround(km_between(*from, *to));
}

void put_on_map(json& row) {
    const auto place = grid_position(row["grid"]);
    row["placed"] = place ? "grid" : row["lat"].is_null() ? "" : "country";
    if (place) row["lat"] = place->lat, row["lon"] = place->lon;
}
}  // namespace ox
