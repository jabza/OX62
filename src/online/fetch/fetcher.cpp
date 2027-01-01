#include "fetcher.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>

#include "../hostile.hpp"
#include "common/log.hpp"

namespace ox::online {
namespace {
constexpr char kept_as[] = "asked";
constexpr double minute = 60, hour = 3600, day = 86400;

double doubled(double first, int failed, double most) {
    return std::min(most, first * std::pow(2, std::min(failed, 30) - 1));
}

bool only_zeros(const std::string& number) {
    return number.find_first_not_of('0') == std::string::npos;
}

// Linux's own table of ways: one that leads everywhere, over a router.
bool has_way(const char* table, size_t to, size_t router) {
    std::ifstream in(table);
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        const std::vector<std::string> row{std::istream_iterator<std::string>(words), {}};
        if (row.size() > std::max(to, router) && only_zeros(row[to]) && !only_zeros(row[router])) return true;
    }
    return false;
}
}  // namespace

bool linux_has_network() {
    return has_way("/proc/net/route", 1, 2) || has_way("/proc/net/ipv6_route", 0, 4);
}

Fetcher::Fetcher(Loop& loop, const Clock& clock, const Store& memory, Around around)
    : loop_(loop), clock_(clock), memory_(memory), around_(std::move(around)), worker_(loop) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    line_ = std::make_unique<Line>();
    if (!around_.has_network) around_.has_network = linux_has_network;
    const std::optional<Stored> kept = memory_.read(kept_as);
    if (!kept || !kept->value.is_object()) return;
    for (const auto& [site, s] : kept->value.items()) {
        if (!around_.sites.contains(site)) continue;
        State& to = state(site);
        // One that lies ahead is from before the clock was set.
        to.last = std::min(number_of(s, "last").value_or(0), clock_.now());
        to.until = std::min(number_of(s, "until").value_or(0), clock_.now() + day);
        to.failed = static_cast<int>(std::clamp(number_of(s, "failed").value_or(0), 0.0, 100.0));
    }
}

Fetcher::~Fetcher() {
    for (auto& [name, s] : states_) loop_.cancel(s.timer);
}

Fetcher::State& Fetcher::state(const std::string& site) {
    rules(site);  // throws for one that isn't there
    return states_[site];
}

bool Fetcher::has_network() const {
    // Without the time no certificate can be checked.
    return clock_.is_set() && around_.has_network();
}

double Fetcher::free_at(const std::string& site) const {
    const auto s = states_.find(site);
    return s == states_.end() ? 0 : std::max(s->second.until, s->second.last + rules(site).apart_s);
}

void Fetcher::later(std::function<void()> fn) {
    loop_.post([fn = std::move(fn), alive = std::weak_ptr(alive_)] {
        if (alive.lock()) fn();
    });
}

void Fetcher::ask(Question question, OnReply fn) {
    const std::string site = question.site;
    State& s = state(site);
    const bool network = has_network();
    if (!network || s.until > clock_.now()) {
        later([fn = std::move(fn), network] { fn({network ? How::no_answer : How::no_internet, 0, "", 0}); });
        return;
    }
    s.waiting.push_back({std::move(question), std::move(fn)});
    later([this, site] { go_on(site); });
}

void Fetcher::go_on(const std::string& site) {
    State& s = state(site);
    if (s.asking || s.waiting.empty()) return;
    loop_.cancel(std::exchange(s.timer, 0));
    if (!has_network() || s.until > clock_.now()) {
        const Reply none{has_network() ? How::no_answer : How::no_internet, 0, "", 0};
        for (Waiting& w : std::exchange(s.waiting, {})) w.fn(none);
        return;
    }
    if (const double free = free_at(site); free > clock_.now()) {
        s.timer = loop_.after(clock_.until(free), [this, site] {
            state(site).timer = 0;
            go_on(site);
        });
        return;
    }
    Waiting next = std::move(s.waiting.front());
    s.waiting.pop_front();
    s.asking = true;
    s.last = clock_.now();
    keep();
    Request r{rules(site).address + next.question.path,
              rules(site).most,
              next.question.headers,
              next.question.body,
              next.question.type,
              around_.pretend_port,
              next.question.has_password};
    worker_.work([this, site, r = std::move(r), fn = std::move(next.fn)] {
        const Reply reply = line_->ask(r, worker_.ending());
        worker_.tell([this, site, reply, fn] { answered(site, reply, fn); });
    });
}

void Fetcher::answered(const std::string& site, const Reply& reply, const OnReply& fn) {
    bool used = false;
    try {
        used = fn(reply);
    } catch (const std::exception& e) {
        log_error(site + ": " + e.what());
    }
    State& s = state(site);
    s.asking = false;
    if (used) {
        if (s.failed) log_info(site + " answers again");
        s.failed = 0;
        s.until = 0;
    } else {
        pause(site, reply);
    }
    keep();
    go_on(site);
}

// Everybody who has OX62 would ask again and again, at the same moment.
void Fetcher::pause(const std::string& site, const Reply& reply) {
    State& s = state(site);
    ++s.failed;
    double wait = doubled(minute, s.failed, 10 * minute);
    if (reply.how == How::no_internet) wait = doubled(minute, s.failed, 5 * minute);
    if (reply.how == How::refused) wait = doubled(hour, s.failed, day);
    s.until = clock_.now() + std::max<double>(wait, reply.wait_s);
    if (s.failed == 1)
        log_warning(site + " didn't answer as it should" +
                    (reply.status ? " (" + std::to_string(reply.status) + ")" : ""));
}

void Fetcher::send_packet(const std::string& site, std::string bytes, std::function<void(bool)> fn) {
    State& s = state(site);
    if (!has_network() || free_at(site) > clock_.now()) {
        later([fn = std::move(fn)] { fn(false); });
        return;
    }
    s.last = clock_.now();
    keep();
    worker_.work([this, to = rules(site).address, bytes = std::move(bytes), fn = std::move(fn)] {
        const bool sent = line_->send_packet(to, bytes, around_.pretend_port);
        worker_.tell([fn, sent] { fn(sent); });
    });
}

void Fetcher::keep() {
    json all = json::object();
    for (const auto& [site, s] : states_)
        all[site] = {{"last", s.last}, {"until", s.until}, {"failed", s.failed}};
    memory_.write(kept_as, {clock_.now(), all});
}
}  // namespace ox::online
