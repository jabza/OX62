#include "sites.hpp"

namespace ox::online {
const Sites& the_sites() {
    static const Sites all{
        // "please do not ask more often than every 15 seconds", www.hamqth.com/developers.php
        {"hamqth", {"https://www.hamqth.com", 15, 4'000'000}},
        // "a sensible query rate", spothole.app
        {"spothole", {"https://spothole.app", 60, 4'000'000}},
        // "users should limit the number of retries to 1 minute intervals", www.spaceweather.gov. The four
        // files have nothing to do with each other, and each is only asked for once an hour.
        {"noaa", {"https://services.swpc.noaa.gov", 1, 500'000}},
        // "no more often than once every five minutes", pskreporter.info/pskdev.html
        {"psk_reporter", {"https://retrieve.pskreporter.info", 300, 2'000'000}},
        // What we heard goes there, in single packets. The same page: at most one in five minutes.
        {"psk_reporter_in", {"udp://report.pskreporter.info:4739", 300, 0}},

        // The next four only get or give something for a person who has a login there and turned them on.
        // Nothing is said about how often. Everybody's confirmations of many years are long.
        {"lotw", {"https://lotw.arrl.org", 5, 16'000'000}},
        {"qrz", {"https://logbook.qrz.com", 2, 4'000'000}},
        {"eqsl", {"https://www.eqsl.cc", 5, 16'000'000}},
        // "60 requests per minute", "500 general requests a day", clublog.org, Support, REST API
        {"clublog", {"https://clublog.org", 2, 4'000'000}},
        // Names and places, for a person who has a login there: www.hamqth.com/developers.php. Apart from
        // the row at the top, as that one is for the lists of spots.
        {"hamqth_names", {"https://www.hamqth.com", 2, 200'000}},

        // "less than 10,000 API calls per day", open-meteo.com/en/terms
        {"open_meteo", {"https://api.open-meteo.com", 10, 500'000}},
        // 500 a day without a key, which api.adsb.lol says itself when it's too much
        {"adsb_lol", {"https://api.adsb.lol", 10, 4'000'000}},
    };
    return all;
}

Sites Pretend::sites() const {
    Sites all = the_sites();
    for (auto& [name, site] : all) {
        const bool packets = site.address.starts_with("udp:");
        site.address = (packets ? "udp" : "http") + std::string("://127.0.0.1:") + std::to_string(port) +
                       (packets ? "" : "/" + name);
    }
    return all;
}
}  // namespace ox::online
