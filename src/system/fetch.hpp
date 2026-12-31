#pragma once
// One request to the internet, in a thread of its own. It says who we are with "OX62/version" and nothing
// else.
#include <functional>
#include <list>
#include <memory>
#include <string>

#include "common/loop.hpp"

namespace ox::system {
struct Request {
    std::string url;
    // Where to save what comes. What is there already is the beginning of it, and it goes on from there.
    // Empty: it's text, for the answer.
    std::string file = "";
    // Called in the thread with each piece as it comes; false stops, which is no failure. Instead of a file.
    std::function<bool(const char*, size_t)> piece = {};
};

struct Fetched {
    bool ok = false;
    long status = 0;  // 200 and so on, 0 without an answer
    std::string text;
};

class Fetch {
public:
    using OnProgress = std::function<void(double got, double of)>;  // bytes; of is 0 when not known
    using OnDone = std::function<void(const Fetched&)>;

    // Both are called on the loop. Destroying this stops it, and then neither is called any more.
    Fetch(Loop& loop, Request request, OnProgress progress, OnDone done);
    ~Fetch();
    Fetch(const Fetch&) = delete;
    Fetch& operator=(const Fetch&) = delete;

private:
    struct Shared;
    static std::list<std::shared_ptr<Shared>>& ending();
    std::shared_ptr<Shared> shared_;
};
}  // namespace ox::system
