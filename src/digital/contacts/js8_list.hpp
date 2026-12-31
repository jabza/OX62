#pragma once
// JS8: its messages, which come in parts, and who sent them.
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

namespace ox::digital::contacts {
// "Q9XYZ: Q0ABC SNR -12"
struct Js8Said {
    std::string from, to;  // to: a callsign, or "@HB", or empty
    std::string text;      // without who sent it, as the list shows it
    std::string report;    // "-12"
    std::string grid;
    bool cq = false, goodbye = false;
    bool heartbeat = false;  // answered by a program, and not by the person
};
Js8Said js8_said(const std::string& text);

struct Js8Message {
    int64_t id = 0;
    double time = 0, last_time = 0;
    std::string text;
    Js8Said said;
    int snr_db = 0;  // as it's sent in a report
    float reads_low_db = 0, late_s = 0, hz = 0;
    std::string speed;
    bool yours = false;
    bool growing = true;
    bool whole = true;    // nothing of it is missing
    bool doubt = false;   // the decoder isn't sure of a part
    bool nobody = false;  // and it was the part that says who it's from
};

class Js8List {
public:
    using Knows = std::function<std::optional<Known>(const std::string& call)>;
    void clear();

    // turn_s: of this row's speed. The message as it is now, with this part of it.
    const Js8Message& read(const Row& row, double turn_s, const std::string& me);
    void add_ours(const std::string& part, double turn, float hz, const std::string& speed);
    void ours_ended(bool whole);
    void drop_old(double now);

    std::vector<std::string> calls() const;
    std::optional<int> report_for(const std::string& call) const;  // how strongly they were heard last

    json messages(const Knows& knows, const std::string& me, const std::string& my_grid) const;
    json stations(const Knows& knows, const std::string& me, const std::string& my_grid) const;

private:
    struct Station {
        Js8Message last;
        std::string grid;
        std::optional<int> hears_you_db;  // as it's shown
        double hears_you_time = 0;
    };
    Js8Message* growing(const Row& row, double turn_s);
    Js8Message& begin(double time);
    void take_in(const Js8Message& m, const std::string& me);
    json row(const Js8Message& m, const Knows& knows, const std::string& me,
             const std::string& my_grid) const;

    std::deque<Js8Message> messages_;          // oldest first
    std::map<std::string, Station> stations_;  // by base callsign
    int64_t next_ = 1;
};
}  // namespace ox::digital::contacts
