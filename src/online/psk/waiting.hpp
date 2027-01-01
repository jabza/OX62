#pragma once
// Who was heard and isn't told yet. PSK Reporter wants to hear of each callsign once in five minutes at most,
// whatever the band, and only once an hour while it stays on the same one.
#include <map>
#include <nlohmann/json.hpp>

#include "packet.hpp"

namespace ox::online::psk {
using json = nlohmann::json;

class Waiting {
public:
    // Rows of the Logbook's `heard`. Only what was read since then out of FT8, FT4, JS8 and WSPR counts, each
    // hearing once. A callsign that the person has corrected afterwards isn't a new hearing.
    void add(const json& rows, double since);
    // Who may be told now, the newest first.
    std::vector<Heard> due(double now) const;
    void told(const std::vector<Heard>& some, double now);
    void clear() { waiting_.clear(); }

    int told_since(double time) const;  // how many callsigns
    size_t size() const { return waiting_.size(); }

    json kept() const;  // who was told, and which hearings were seen. Not who is waiting
    void take_kept(const json& kept);

private:
    std::map<std::string, Heard> waiting_;  // by callsign and band
    std::map<std::string, double> told_;    // the same, and by callsign alone
    std::map<int64_t, double> seen_;        // the rows by their id, and when they were heard last
};
}  // namespace ox::online::psk
