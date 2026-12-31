#include "places.hpp"

#include <cmath>

#include "text.hpp"

namespace ox::stations {
namespace {
constexpr double units = 1e4;  // of a degree, in towns.db

int64_t to_units(double degrees) {
    return std::llround(degrees * units);
}

// Of a whole square, the country and the clock most of its people have.
void most_people(const Database& towns, Place& p) {
    Query q(towns,
            "SELECT t.cc, z.name FROM town t JOIN zone z ON z.id = t.zone WHERE t.other = 0 AND t.lat "
            "BETWEEN ? AND ? "
            "AND t.lon BETWEEN ? AND ? GROUP BY 1, 2 ORDER BY sum(t.people) DESC LIMIT 1");
    q.bind(1, to_units(p.at->lat - 0.5)).bind(2, to_units(p.at->lat + 0.5));
    q.bind(3, to_units(p.at->lon - 1)).bind(4, to_units(p.at->lon + 1));
    if (q.next()) p.cc = q.text(0), p.zone = q.text(1);
}

// The nearest town within so many degrees north or south, and as far east or west.
bool nearest_town(const Database& towns, double reach, Place& p) {
    const double narrow = std::max(std::cos(p.at->lat * M_PI / 180), 0.05);
    const double wide = reach / narrow, here = p.at->lon;
    // One in a corner of the box can be farther than another just outside it.
    double least = reach * units;
    std::string cc, zone;
    // First which one it is, for which the index is enough, and then its row.
    Query q(towns,
            "SELECT t.name, a.name, t.cc, z.name, near.far FROM ("
            "SELECT key, n, (lat - ?1) * (lat - ?1) + (lon - ?2) * (lon - ?2) * ?3 / 1000 AS far FROM town "
            "WHERE other = 0 AND lat BETWEEN ?1 - ?4 AND ?1 + ?4 AND lon BETWEEN ?2 - ?5 AND ?2 + ?5 "
            "ORDER BY far LIMIT 1) near JOIN town t ON t.key = near.key AND t.n = near.n "
            "JOIN area a ON a.id = t.area JOIN zone z ON z.id = t.zone");
    // Near 180 degrees the box goes on at the other end of the map.
    for (const double lon : {here, here > 0 ? here - 360 : here + 360}) {
        if (std::abs(lon) > 180 + wide) continue;
        q.again();
        q.bind(1, to_units(p.at->lat)).bind(2, to_units(lon)).bind(3, std::llround(narrow * narrow * 1000));
        q.bind(4, to_units(reach)).bind(5, to_units(wide));
        if (!q.next() || std::sqrt(q.real(4)) > least) continue;
        least = std::sqrt(q.real(4));
        p.town = q.text(0);
        p.area = q.text(1);
        cc = q.text(2);
        zone = q.text(3);
    }
    if (cc.empty()) return false;
    if (p.cc.empty()) p.cc = cc, p.zone = zone;
    return true;
}

void use_country(const Database& towns, const std::string& chosen, Place& p) {
    Query q(towns,
            "SELECT c.name, z.name, c.lat, c.lon FROM country c LEFT JOIN zone z ON z.id = c.zone WHERE c.cc "
            "= ?");
    q.bind(1, chosen.empty() ? p.cc : chosen);
    if (!q.next()) return;
    p.country = q.text(0);
    if (chosen.empty()) return;
    // The square lies in another country, by our reckoning: then its clock isn't this country's either.
    if (p.cc != chosen) p.zone = q.text(1);
    p.cc = chosen;
    if (!p.at) p.at = Position{q.real(2) / units, q.real(3) / units};
}
}  // namespace

Place find_place(const Database* towns, const std::string& grid, const std::string& country_code) {
    Place p;
    p.grid = grid;
    p.at = grid_position(grid);
    if (grid.size() < 4) p.at.reset();  // too wide to say anything
    p.grid_known = p.at.has_value();
    p.whole_square = p.grid_known && grid.size() == 4;
    p.sure = p.grid_known && !p.whole_square;
    if (towns) {
        if (p.at && p.whole_square) most_people(*towns, p);
        // 1000 km is enough, even at sea. Most often there is one close by, and that is found much sooner.
        for (double reach : {0.2, 1.0, 9.0})
            if (p.at && nearest_town(*towns, reach, p)) break;
        use_country(*towns, country_code, p);
    }
    if (p.at) p.region = itu_region(*p.at);
    return p;
}

std::string aircraft_area(const Place& place) {
    if (place.region == 2) return "americas";
    if (place.region == 3) return "asia";
    return place.at && place.at->lat < 36 ? "africa" : "europe";
}

std::vector<Town> find_towns(const Database& towns, const std::string& text, int max) {
    std::vector<Town> out;
    const std::string key = letters_only(text);
    if (key.size() < 2) return out;
    // Thousands of towns begin with the same two letters. The big ones have an index of their own, and when
    // they fill the list, no other can be in it.
    for (const char* which : {"t.key = ?1 OR (t.other = 0 AND t.people >= 100000 AND ", "("}) {
        const std::string sql =
            std::string(
                "SELECT t.name, a.name, t.cc, c.name, t.lat, t.lon, z.name FROM town t "
                "JOIN area a ON a.id = t.area JOIN zone z ON z.id = t.zone "
                "LEFT JOIN country c ON c.cc = t.cc WHERE ") +
            which +
            "t.key >= ?1 AND t.key < ?1 || '{') "
            "GROUP BY t.cc, t.lat, t.lon ORDER BY min(t.key <> ?1), min(t.other), t.people DESC LIMIT ?2";
        Query q(towns, sql.c_str());
        q.bind(1, key).bind(2, max);
        out.clear();
        while (q.next())
            out.push_back({q.text(0), q.text(1), q.text(2), q.text(3),
                           grid_of({q.real(4) / units, q.real(5) / units}), q.text(6)});
        if (out.size() == static_cast<size_t>(max)) break;
    }
    return out;
}
}  // namespace ox::stations
