#pragma once
// What fills this service, each in a folder of its own. A part offers its doors, and works only through
// Online (online.hpp), never through another part: what one of them has for another goes over D-Bus, as it
// does for everybody else. So they can be built and tested one by one, and one that is wrong doesn't spoil
// the others.
//
// Everything here is called on the loop.
#include <memory>

namespace ox::online {
class Online;

class Part {
public:
    virtual ~Part() = default;

    // The settings are known, and so are the radio and the person's place if they can be. Here it takes its
    // name on D-Bus.
    virtual void start() = 0;
    // Online::home() is another place, or isn't known any more.
    virtual void home_changed() {}
    // Online::radio() has changed.
    virtual void radio_changed() {}
    // Online::sky() has new figures.
    virtual void sky_changed() {}
};

std::unique_ptr<Part> activity_part(Online&);  // activity/: who has been reported on air
std::unique_ptr<Part> bands_part(Online&);     // bands/: the forecast, what you hear, and the beacons
std::unique_ptr<Part> explore_part(Online&);   // explore/: what is worth hearing now
std::unique_ptr<Part> psk_part(Online&);       // psk/: tells PSK Reporter what was heard, if that is on
std::unique_ptr<Part> logbook_part(Online&);   // logbook/: LoTW, QRZ, eQSL and Club Log, and HamQTH's names
std::unique_ptr<Part> flights_part(Online&);   // flights/: aircraft near you
std::unique_ptr<Part> weather_part(Online&);   // weather/: the forecast, and what comes over the radio
}  // namespace ox::online
