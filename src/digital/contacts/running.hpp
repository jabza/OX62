#pragma once
// What somebody says in running text (RTTY, PSK31, PSK63, Olivia), as far as a contact needs it: who, whether
// it's to us, a report, their name and grid square, and a goodbye.
#include <set>
#include <string>
#include <vector>

namespace ox::digital::contacts {
struct Spoken {
    int number = 0;    // of the message. It grows while it's coming in
    std::string from;  // empty when no callsign came through for certain
    bool to_us = false;
    std::string report, name, grid;
    bool goodbye = false;
};

class Running {
public:
    void begin(const std::string& me);
    // calls: those that ended with this text and were read for certain. What the message under way says so
    // far, and before it those that ended meanwhile.
    std::vector<Spoken> read(const std::string& text, const std::vector<std::string>& calls, double time);
    // We are sending, so what comes after it is an answer. What was said until now.
    std::vector<Spoken> end();

private:
    void word(const std::string& w);
    size_t behind_de(const std::string& w) const;
    void spoken_by(const std::string& call);
    void next();

    std::string me_, word_;
    std::vector<std::string> last_;  // the words before, newest at the end
    std::set<std::string> certain_;
    std::vector<Spoken> ended_;
    Spoken now_;
    double heard_ = 0;
    int number_ = 1;
};

// Whether a text that we send ends the contact, and the report in it, or empty.
bool says_goodbye(const std::string& text);
std::string report_in(const std::string& text);
}  // namespace ox::digital::contacts
