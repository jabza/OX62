#pragma once
// How many stations others hear on each band, for Bands: from people's reports and from automatic receivers.
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "callsigns.hpp"
#include "read.hpp"
#include "report.hpp"

namespace ox::online::activity {
constexpr double counted_s = 1800;

// What automatic receivers have heard, each station once for each band.
class Skimmers {
public:
    void add(const std::vector<Skimmed>& some, double now);
    void drop_old(double now);
    // Callsigns by band.
    std::map<std::string, std::set<std::string>> stations(double now) const;

private:
    std::map<std::pair<std::string, std::string>, double> last_;  // band and callsign: when
};

struct Spot {
    std::string band;
    Position at;
    int stations = 0;
};
struct Counted {
    std::map<std::string, int> stations;  // by band
    std::vector<Spot> places;             // for the map: one for each place, or country, on each band
};
// Everybody of the last half hour. near: only those heard on your own continent. Then skimmers has to be what
// was heard there.
Counted count(const std::vector<Report>& reports, const Skimmers& skimmers, bool near, Callsigns& callsigns,
              double now);
}  // namespace ox::online::activity
