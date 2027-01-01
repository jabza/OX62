#pragma once
// Exactly which tone a station has, several times a second, for the tuning bars and for lining up. The finder
// says whether somebody keys and about where; this listens there more closely and more often, and goes along
// at once when the dial turns.
#include <span>

#include "finder.hpp"

namespace ox::morse {
class Pitch {
public:
    // Answers whether it has looked, which it does six times a second while somebody keys.
    bool hear(std::span<const float> sound, const Keyed& keyed);
    // The dial went this much up, and with it every tone.
    void moved(float hz);
    void forget();

    float hz() const { return hz_; }  // between two letters, or with nobody there, 0

private:
    float look() const;
    Tones tones_;
    float about_ = 0, noise_ = 0;  // where it listens, 0: nowhere
    float hz_ = 0, before_ = 0;    // and what the last look found
    int rows_ = 0;                 // since it looked
    int samples_moving_ = 0;       // for so long the finder doesn't know yet where they are now
};
}  // namespace ox::morse
