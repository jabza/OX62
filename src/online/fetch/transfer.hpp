#pragma once
// One question to one site, and its answer. The only file that opens anything to the internet. It waits, so
// it runs on a worker.
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ox::online {
enum class How {
    ok,
    no_internet,  // the name couldn't even be looked up
    no_answer,    // nothing came, or not all of it, or the site has a fault. It may pass
    refused,      // the site says no, and will say it again
};

struct Request {
    std::string address;               // all of it
    size_t most = 0;                   // bytes, unpacked
    std::vector<std::string> headers;  // "Authorization: Bearer ..."
    std::string body, type;            // with a type it's sent with POST
    uint16_t pretend_port = 0;         // for tests: http, and only to this port of this computer
    // With a header, a type or this, no redirect is followed: what they say is for this site only.
    bool has_password = false;  // in the address
};

struct Reply {
    How how = How::no_answer;
    long status = 0;    // what the site answered with, 0 when it didn't
    std::string body;   // also of a refusal, as it may say why
    long wait_s = 0;    // the site asks to be left alone so long
    bool went = false;  // some of the question has left, so it may have arrived although no answer came

    // Only what was asked for isn't there any more. That's no reason to leave the whole site alone.
    bool gone() const { return status == 404 || status == 410; }
};

class Line {
public:
    Line();
    ~Line();
    Line(const Line&) = delete;
    Line& operator=(const Line&) = delete;

    Reply ask(const Request& request, const std::atomic<bool>& ending);
    // One UDP packet. false when it couldn't be sent. Nobody can know whether it arrived.
    bool send_packet(const std::string& address, const std::string& bytes, uint16_t pretend_port);

private:
    struct Parts;
    std::unique_ptr<Parts> parts_;  // kept, so that a site asked every minute finds its connection open
};
}  // namespace ox::online
