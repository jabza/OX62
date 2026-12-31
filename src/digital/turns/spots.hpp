#pragma once
// Who was heard in WSPR, where they are and how far away. The Logbook's Heard is told as well.
#include <deque>
#include <map>
#include <string>

#include "digital/digital.hpp"

namespace ox::digital {
class Spots {
public:
    explicit Spots(Digital& digital);
    ~Spots() { digital_.loop().cancel(telling_); }

    void read(const Row& row);
    json newest_first() const;

private:
    void place(json& spot) const;
    void tell();
    void countries(const json& answer);

    Digital& digital_;
    Client stations_, logbook_;
    std::deque<json> spots_;
    std::map<std::string, json> countries_;  // of a callsign, as Stations says it
    json heard_ = json::array();             // for the Logbook
    Loop::Id telling_ = 0;
};
}  // namespace ox::digital
