#include "site.hpp"

#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <stdexcept>

namespace ox::online {
namespace {
int open_at(int type, uint16_t port) {
    const int fd = socket(AF_INET, type | SOCK_CLOEXEC, 0);
    sockaddr_in here{};
    here.sin_family = AF_INET;
    here.sin_port = htons(port);
    here.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(fd, reinterpret_cast<sockaddr*>(&here), sizeof here) == 0) return fd;
    close(fd);
    return -1;
}

uint16_t port_of(int fd) {
    sockaddr_in here{};
    socklen_t size = sizeof here;
    getsockname(fd, reinterpret_cast<sockaddr*>(&here), &size);
    return ntohs(here.sin_port);
}

bool readable(int fd, int ms) {
    pollfd p{fd, POLLIN, 0};
    return poll(&p, 1, ms) > 0;
}
}  // namespace

PretendSite::PretendSite() {
    // One that is free for both.
    for (int tries = 0; tries < 50 && udp_ < 0; ++tries) {
        if (server_ >= 0) close(server_);
        server_ = open_at(SOCK_STREAM, 0);
        udp_ = open_at(SOCK_DGRAM, port_ = port_of(server_));
    }
    if (udp_ < 0 || listen(server_, 16) || pipe(stop_))
        throw std::runtime_error("no port for the pretend site");
    thread_ = std::thread([this] { run(); });
}

PretendSite::~PretendSite() {
    close(stop_[1]);
    thread_.join();
    for (const int fd : {server_, udp_, stop_[0]}) close(fd);
}

void PretendSite::answer(const std::string& begins, Answerer fn) {
    const std::lock_guard lock(mutex_);
    answers_[begins] = std::move(fn);
}

std::vector<Asked> PretendSite::asked(const std::string& begins) const {
    const std::lock_guard lock(mutex_);
    std::vector<Asked> all;
    for (const Asked& a : asked_)
        if (a.path.starts_with(begins)) all.push_back(a);
    return all;
}

std::vector<std::string> PretendSite::packets() const {
    const std::lock_guard lock(mutex_);
    return packets_;
}

void PretendSite::run() {
    for (;;) {
        pollfd p[] = {{server_, POLLIN, 0}, {udp_, POLLIN, 0}, {stop_[0], POLLIN, 0}};
        poll(p, 3, -1);
        if (p[2].revents) return;
        if (p[1].revents) {
            char bytes[65536];
            const ssize_t n = recv(udp_, bytes, sizeof bytes, 0);
            const std::lock_guard lock(mutex_);
            if (n >= 0) packets_.emplace_back(bytes, static_cast<size_t>(n));
        }
        if (p[0].revents) {
            const int connection = accept(server_, nullptr, nullptr);
            serve(connection);
            close(connection);
        }
    }
}

void PretendSite::serve(int connection) {
    std::string whole;
    size_t size = std::string::npos;
    while (whole.size() < size && readable(connection, 2000)) {
        char bytes[4096];
        const ssize_t n = recv(connection, bytes, sizeof bytes, 0);
        if (n <= 0) break;
        whole.append(bytes, static_cast<size_t>(n));
        const size_t end = whole.find("\r\n\r\n");
        if (size != std::string::npos || end == std::string::npos) continue;
        const size_t at = whole.find("Content-Length: ");
        size = end + 4 + (at < end ? std::stoul(whole.substr(at + 16)) : 0);
    }
    const size_t from = whole.find(' ') + 1, to = whole.find(' ', from);
    if (from == 0 || to == std::string::npos) return;
    const Asked question{whole.substr(from, to - from), whole};

    Answerer fn;
    {
        const std::lock_guard lock(mutex_);
        asked_.push_back(question);
        for (const auto& [begins, answerer] : answers_)  // in order, so the longest comes last
            if (question.path.starts_with(begins)) fn = answerer;
    }
    const Answered a = fn ? fn(question) : Answered{404, "nothing here"};
    if (a.after_ms && readable(stop_[0], a.after_ms)) return;
    const std::string answer =
        "HTTP/1.1 " + std::to_string(a.status) +
        " \r\nConnection: close\r\nContent-Length: " + std::to_string(a.body.size() + (a.cut ? 1000 : 0)) +
        "\r\n" + a.headers + "\r\n" + a.body;
    for (size_t sent = 0; sent < answer.size();) {
        const ssize_t n = send(connection, answer.data() + sent, answer.size() - sent, MSG_NOSIGNAL);
        if (n <= 0) return;  // whoever asked has had enough
        sent += static_cast<size_t>(n);
    }
}
}  // namespace ox::online
