#pragma once
// The one way to the internet. Whoever wants something says which site and which path. This sees to it that
// no site is asked more often than it allows, leaves one alone for longer and longer while it doesn't answer,
// and asks nobody at all while there is no network.
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../clock.hpp"
#include "../store.hpp"
#include "../worker.hpp"
#include "sites.hpp"
#include "transfer.hpp"

namespace ox::online {
struct Question {
    std::string site;  // its name in sites.cpp
    std::string path;  // "/api/v2/spots?limit=200". It may have a key in it, so it's never logged
    std::vector<std::string> headers{};  // "Authorization: Bearer ..."
    std::string body{}, type{};          // with a type, this is sent
    bool has_password = false;           // in the path, so no redirect is followed
};

class Fetcher {
public:
    struct Around {
        Sites sites = the_sites();
        uint16_t pretend_port = 0;
        std::function<bool()> has_network;  // without one, Linux is asked
    };
    // memory: where the last question to each site is kept, so that a service that starts again and again
    // doesn't ask again and again.
    Fetcher(Loop& loop, const Clock& clock, const Store& memory, Around around);
    ~Fetcher();

    // Gets the answer on the loop, never before ask() is done, and says whether it could be used. After one
    // that couldn't, the site is left alone for a while, longer each time: so "true" for a "no" that was to
    // be expected, and "false" for an answer that makes no sense. Questions for one site wait for each other.
    // One that can't be asked now is answered at once, with no_internet or no_answer.
    using OnReply = std::function<bool(const Reply&)>;
    void ask(Question question, OnReply fn);

    // One packet to a site that takes them (udp:). fn says whether it could be sent.
    void send_packet(const std::string& site, std::string bytes, std::function<void(bool)> fn);

    bool has_network() const;
    // When this site can be asked again, UTC. In the past when it can be asked now.
    double free_at(const std::string& site) const;

private:
    struct Waiting {
        Question question;
        OnReply fn;
    };
    struct State {
        double last = 0, until = 0;  // the last question, and when the pause ends
        int failed = 0;              // times, one after the other
        std::deque<Waiting> waiting;
        bool asking = false;
        Loop::Id timer = 0;
    };
    State& state(const std::string& site);
    const Site& rules(const std::string& site) const { return around_.sites.at(site); }
    void go_on(const std::string& site);
    void answered(const std::string& site, const Reply& reply, const OnReply& fn);
    void pause(const std::string& site, const Reply& reply);
    void later(std::function<void()> fn);
    void keep();

    Loop& loop_;
    const Clock& clock_;
    const Store& memory_;
    Around around_;
    std::map<std::string, State> states_;
    std::unique_ptr<Line> line_;  // only the worker uses it
    std::shared_ptr<void> alive_ = std::make_shared<char>();
    Worker worker_;
};

// Whether Linux knows a way to the internet. While the radio is a hotspot, or nothing is joined, there is
// none.
bool linux_has_network();
}  // namespace ox::online
