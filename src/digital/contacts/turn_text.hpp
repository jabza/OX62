#pragma once
// The messages of FT8, FT4 and FT2: what one says, and how ours are written.
#include <string>
#include <vector>

namespace ox::digital::contacts {
enum class Says {
    nothing,       // to anybody in particular: free text, or what didn't come through for certain
    cq,            // "CQ Q9XYZ IO91"
    call,          // two callsigns, with a grid square or something that isn't any of these
    report,        // "-07"
    r_report,      // "R-07"
    confirmation,  // "RR73", "RRR"
    goodbye,       // "73"
};

struct Said {
    Says what = Says::nothing;
    std::string from;     // empty when it isn't known for certain
    std::string to;       // empty in a CQ. "..." is somebody whose callsign has only come as a code
    std::string grid;     // of the sender
    int db = 0;           // the report
    std::string only_to;  // of a CQ for certain people: "DX", "EU", "TEST"
};

// One message says one thing, but an expedition ends one contact and begins the next in the same.
std::vector<Said> said(const std::string& text);

std::string report_text(int db);  // "-07", within what the message can carry
std::string cq(const std::string& me, const std::string& grid);
// "THEM ME LAST" with a report in it, or with an empty last word or a grid square or "RR73" or "73". An
// unusual callsign makes it another one.
std::string to_them(const std::string& them, const std::string& me, const std::string& last);
}  // namespace ox::digital::contacts
