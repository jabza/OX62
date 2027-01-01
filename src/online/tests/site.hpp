#pragma once
// A site on this computer that plays all the others: http://127.0.0.1:PORT/hamqth/... and so on (Pretend in
// fetch/sites.hpp), and takes packets at the same port. What it answers is up to the test, also answers that
// no honest site would give. It has a thread of its own, as what asks it may wait for it.
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ox::online {
struct Asked {
    std::string path;   // all of it, with what is behind the "?"
    std::string whole;  // the question with every header, and its body
};

struct Answered {
    int status = 200;
    std::string body;
    std::string headers{};  // each with "\r\n"
    int after_ms = 0;
    bool cut = false;  // says that there is more, and hangs up
};

class PretendSite {
public:
    PretendSite();
    ~PretendSite();
    PretendSite(const PretendSite&) = delete;
    PretendSite& operator=(const PretendSite&) = delete;

    uint16_t port() const { return port_; }

    // For every path that begins like this. The longest beginning wins. Anything else is a 404.
    using Answerer = std::function<Answered(const Asked&)>;
    void answer(const std::string& begins, Answerer fn);
    void answer(const std::string& begins, const std::string& body) {
        answer(begins, [body](const Asked&) { return Answered{200, body}; });
    }

    std::vector<Asked> asked(const std::string& begins) const;
    int count(const std::string& begins) const { return static_cast<int>(asked(begins).size()); }
    std::vector<std::string> packets() const;

private:
    void run();
    void serve(int connection);

    uint16_t port_ = 0;
    int server_ = -1, udp_ = -1, stop_[2];
    mutable std::mutex mutex_;
    std::map<std::string, Answerer> answers_;
    std::vector<Asked> asked_;
    std::vector<std::string> packets_;
    std::thread thread_;
};
}  // namespace ox::online
