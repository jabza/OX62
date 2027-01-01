// The one way to the internet: what it lets through, how often it asks, and how it gives up.
#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>

#include <set>

#include "../fetch/address.hpp"
#include "world.hpp"

using namespace ox::online;

namespace {
bool open_to(const char* address) {
    sockaddr_in four{};
    sockaddr_in6 six{};
    four.sin_family = AF_INET;
    six.sin6_family = AF_INET6;
    if (inet_pton(AF_INET, address, &four.sin_addr) == 1) return is_public(reinterpret_cast<sockaddr&>(four));
    CHECK_EQ(inet_pton(AF_INET6, address, &six.sin6_addr), 1);
    return is_public(reinterpret_cast<sockaddr&>(six));
}

void addresses() {
    for (const char* good :
         {"1.1.1.1", "9.255.255.255", "11.0.0.0", "100.63.255.255", "172.15.0.1", "172.32.0.1", "192.167.1.1",
          "192.169.1.1", "223.255.255.255", "2606:4700::1111", "2a00::1", "64:ff9b::1.1.1.1"})
        if (!CHECK(open_to(good))) std::fprintf(stderr, "  %s\n", good);
    for (const char* bad : {"0.0.0.0",
                            "10.0.0.1",
                            "100.64.0.1",
                            "127.0.0.1",
                            "127.9.9.9",
                            "169.254.1.1",
                            "172.16.0.1",
                            "172.31.255.255",
                            "192.168.1.1",
                            "192.0.2.1",
                            "198.18.0.1",
                            "224.0.0.251",
                            "255.255.255.255",
                            "::",
                            "::1",
                            "fe80::1",
                            "fc00::1",
                            "fd12::1",
                            "ff02::fb",
                            "::ffff:192.168.1.1",
                            "::127.0.0.1",
                            "64:ff9b::192.168.1.1",
                            "2002:c0a8:0101::1",
                            "2001::1",
                            "2001:db8::1",
                            "3fff::1"})
        if (!CHECK(!open_to(bad))) std::fprintf(stderr, "  %s\n", bad);
    sockaddr other{};
    other.sa_family = AF_UNIX;
    CHECK(!is_public(other));
}

// ---- One question

struct OneLine {
    Reply ask(const std::string& path, size_t most = 100'000) {
        return line.ask({address + path, most, {}, "", "", site.port()}, ending);
    }
    PretendSite site;
    Line line;
    std::atomic<bool> ending = false;
    std::string address = "http://127.0.0.1:" + std::to_string(site.port());
};

void one_question() {
    OneLine l;
    l.site.answer("/good", "hello");
    const Reply r = l.ask("/good?x=1");
    CHECK(r.how == How::ok);
    CHECK_EQ(r.body, "hello");

    // Who we are, and nothing else that could tell anybody apart.
    const std::string asked = l.site.asked("/good")[0].whole;
    CHECK(asked.find("User-Agent: OX62/" OX62_VERSION "\r\n") != std::string::npos);
    for (const char* not_there : {"Referer", "Cookie", "From:", "Accept-Language"})
        CHECK(asked.find(not_there) == std::string::npos);

    CHECK(l.ask("/missing").how == How::refused);
    for (const auto& [status, how] : std::map<int, How>{{400, How::refused},
                                                        {401, How::refused},
                                                        {403, How::refused},
                                                        {408, How::no_answer},
                                                        {429, How::no_answer},
                                                        {500, How::no_answer},
                                                        {503, How::no_answer}}) {
        l.site.answer("/status",
                      [status](const Asked&) { return Answered{status, "why", "Retry-After: 120\r\n"}; });
        const Reply no = l.ask("/status");
        CHECK(no.how == how);
        CHECK_EQ(no.status, status);
        CHECK_EQ(no.wait_s, 120);
        CHECK_EQ(no.body, "why");
    }
    l.site.answer("/status", [](const Asked&) { return Answered{503, "", "Retry-After: 99999999999\r\n"}; });
    CHECK_EQ(l.ask("/status").wait_s, 86400);
}

void too_much_and_too_little() {
    OneLine l;
    l.site.answer("/big", std::string(100'001, 'x'));
    l.site.answer("/fits", std::string(100'000, 'x'));
    l.site.answer("/cut", [](const Asked&) { return Answered{200, "half", "", 0, true}; });
    CHECK(l.ask("/fits").how == How::ok);
    for (const char* bad : {"/big", "/cut"}) {
        const Reply r = l.ask(bad);
        CHECK(r.how == How::no_answer);
        CHECK_EQ(r.body, "");
    }
    // Packed, it's small: 200 kB of zeros in gzip.
    std::string bomb("\x1f\x8b\x08\x00\x00\x00\x00\x00\x02\x03", 10);
    for (int i = 0; i < 4; ++i) bomb += std::string("\x01\xff\xff\x00\x00", 5) + std::string(65535, '0');
    l.site.answer("/bomb",
                  [bomb](const Asked&) { return Answered{200, bomb, "Content-Encoding: gzip\r\n"}; });
    CHECK(l.ask("/bomb").how == How::no_answer);

    // Whoever switches the radio off doesn't wait for a slow site.
    l.site.answer("/slow", [](const Asked&) { return Answered{200, "late", "", 8000}; });
    std::thread ends([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        l.ending = true;
    });
    const auto began = std::chrono::steady_clock::now();
    CHECK(l.ask("/slow").how == How::no_answer);
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(3));
    ends.join();
}

void redirects() {
    OneLine l;
    PretendSite home;  // another port stands for another computer
    home.answer("/", "the router");
    l.site.answer("/there", "found");
    const auto to = [&](const std::string& where) {
        l.site.answer("/from",
                      [where](const Asked&) { return Answered{302, "", "Location: " + where + "\r\n"}; });
        return l.ask("/from");
    };
    CHECK_EQ(to("/there").body, "found");
    for (const std::string& bad :
         {"http://127.0.0.1:" + std::to_string(home.port()) + "/", std::string("http://192.168.1.1/"),
          std::string("http://[::1]/"), std::string("https://127.0.0.1/"), std::string("ftp://127.0.0.1/"),
          std::string("file:///etc/passwd"), std::string("gopher://127.0.0.1:1/x")}) {
        const Reply r = to(bad);
        CHECK(r.how == How::no_answer);
        CHECK_EQ(r.body, "");
    }
    CHECK_EQ(home.count("/"), 0);
    const int before = l.site.count("/from");
    CHECK(to("/from").how == How::no_answer);  // round and round
    CHECK_EQ(l.site.count("/from") - before, 4);

    // What is sent goes to nobody else.
    l.site.answer("/from", [](const Asked&) { return Answered{307, "", "Location: /there\r\n"}; });
    const int there = l.site.count("/there");
    const Reply r = l.line.ask(
        {l.address + "/from", 1000, {"Authorization: Bearer k"}, "a=1", "text/plain", l.site.port()},
        l.ending);
    CHECK_EQ(r.status, 307);
    CHECK_EQ(l.site.count("/there"), there);
    const std::string asked = l.site.asked("/from").back().whole;
    CHECK(asked.starts_with("POST /from "));
    CHECK(asked.find("Authorization: Bearer k\r\n") != std::string::npos);
    CHECK(asked.ends_with("\r\n\r\na=1"));
    // Nor is a key that goes with a question.
    const Reply asking =
        l.line.ask({l.address + "/from", 1000, {"X-Api-Key: k"}, "", "", l.site.port()}, l.ending);
    CHECK(asking.how == How::no_answer);
    CHECK_EQ(l.site.count("/there"), there);
}

// A site that keeps the line open after an answer, and hangs up on whatever is asked next. curl would then
// ask again by itself.
struct HangsUp {
    HangsUp() {
        server = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in me{};
        me.sin_family = AF_INET;
        me.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t n = sizeof me;
        CHECK_EQ(bind(server, reinterpret_cast<sockaddr*>(&me), n) + listen(server, 5), 0);
        getsockname(server, reinterpret_cast<sockaddr*>(&me), &n);
        port = ntohs(me.sin_port);
        thread = std::thread([this] { run(); });
    }
    ~HangsUp() {
        shutdown(server, SHUT_RDWR);
        thread.join();
        close(server);
    }
    void run() {
        std::vector<pollfd> open{{server, POLLIN, 0}};
        std::set<int> answered;
        for (int c;;) {
            poll(open.data(), open.size(), -1);
            for (size_t i = open.size() - 1; i > 0; --i)
                if (open[i].revents && !answer(open[i].fd, answered.insert(open[i].fd).second)) {
                    close(open[i].fd);
                    answered.erase(open[i].fd);
                    open.erase(open.begin() + static_cast<long>(i));
                }
            if (!open[0].revents) continue;
            if ((c = accept(server, nullptr, nullptr)) < 0) break;
            open.push_back({c, POLLIN, 0});
        }
        for (size_t i = 1; i < open.size(); ++i) close(open[i].fd);
    }
    // Whether the line stays open.
    bool answer(int c, bool first) {
        char bytes[4096];
        const ssize_t got = recv(c, bytes, sizeof bytes, 0);
        const bool post = got > 0 && std::string(bytes, static_cast<size_t>(got)).starts_with("POST");
        posts += post;
        const std::string ok = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";
        return got > 0 && first && !post && send(c, ok.data(), ok.size(), MSG_NOSIGNAL) > 0;
    }
    int server;
    uint16_t port = 0;
    std::atomic<int> posts = 0;
    std::thread thread;
};

// Contacts must not get to a site twice. So nothing is sent twice, and it's known whether something has gone.
void sent_once() {
    OneLine l;
    HangsUp h;
    const std::string address = "http://127.0.0.1:" + std::to_string(h.port) + "/";
    CHECK_EQ(l.line.ask({address, 1000, {}, "", "", h.port}, l.ending).body, "ok");
    const Reply r = l.line.ask({address, 1000, {}, "a=1", "text/plain", h.port}, l.ending);
    CHECK(r.how == How::no_answer && r.went);
    CHECK_EQ(h.posts, 1);

    l.site.answer("/cut", [](const Asked&) { return Answered{200, "half", "", 0, true}; });
    CHECK(l.ask("/cut").went);
    PretendSite* gone = new PretendSite;
    const uint16_t port = gone->port();
    delete gone;
    CHECK(!l.line
               .ask({"http://127.0.0.1:" + std::to_string(port) + "/", 1000, {}, "a=1", "text/plain", port},
                    l.ending)
               .went);

    // An address with a password in it is for this site only.
    l.site.answer("/there", "found");
    l.site.answer("/from", [](const Asked&) { return Answered{302, "", "Location: /there\r\n"}; });
    const Reply no =
        l.line.ask({l.address + "/from?password=x", 1000, {}, "", "", l.site.port(), true}, l.ending);
    CHECK_EQ(no.status, 302);
    CHECK_EQ(l.site.count("/there"), 0);
}

// As on a radio, without a pretend port: only https, and only the internet.
void only_the_internet() {
    OneLine l;
    l.site.answer("/", "home");
    const auto real = [&](const std::string& address) {
        return l.line.ask({address, 1000, {}, "", "", 0}, l.ending);
    };
    CHECK(real(l.address + "/").how == How::no_answer);
    CHECK(real("https://127.0.0.1:" + std::to_string(l.site.port()) + "/").how == How::no_answer);
    CHECK_EQ(l.site.count("/"), 0);
    CHECK(!l.line.send_packet("udp://127.0.0.1:" + std::to_string(l.site.port()), "x", 0));
    CHECK(l.line.send_packet("udp://127.0.0.1:" + std::to_string(l.site.port()), "x", l.site.port()));
    for (const auto& [name, site] : the_sites())
        CHECK(site.address.starts_with("https://") || site.address == "udp://report.pskreporter.info:4739");
}

// ---- How often

struct Fetching {
    explicit Fetching(double speed) : time(new_years_eve, speed), clock(time.clock()), memory(folder.path) {
        begin();
    }
    void begin() {
        fetcher.reset();
        Fetcher::Around around{Pretend{site.port()}.sites(), site.port(), [this] { return network; }};
        fetcher = std::make_unique<Fetcher>(loop, clock, memory, around);
    }
    // How it ended. used: what whoever asked thinks of the answer.
    How ask(const std::string& name, bool used = true) {
        std::optional<How> how;
        fetcher->ask({name, "/x"}, [&](const Reply& r) {
            how = r.how;
            return used && r.how == How::ok;
        });
        CHECK(!how);  // never before ask() is done
        CHECK(ox::wait_for(loop, 10'000, [&] { return how.has_value(); }));
        return how.value_or(How::no_answer);
    }
    double wait(const std::string& name) { return fetcher->free_at(name) - clock.now(); }

    ox::Loop loop;
    Folder folder;
    FastTime time;
    Clock clock;
    Store memory;
    PretendSite site;
    bool network = true;
    std::unique_ptr<Fetcher> fetcher;
};

bool about(double got, double want) {
    return CHECK(got > want * 0.9 - 2 && got <= want + 1) ||
           (std::fprintf(stderr, "  %g, not %g\n", got, want), false);
}

void not_too_often() {
    Fetching f(30);
    f.site.answer("/hamqth", "ok");
    CHECK(f.ask("hamqth") == How::ok);
    about(f.wait("hamqth"), 15);
    // Another one waits, and isn't forgotten.
    const double began = f.clock.now();
    CHECK(f.ask("hamqth") == How::ok);
    CHECK(f.clock.now() - began > 10);
    CHECK_EQ(f.site.count("/hamqth"), 2);

    // A service that starts again and again doesn't ask again and again.
    f.begin();
    about(f.wait("hamqth"), 15);
}

void pauses_grow() {
    Fetching f(600);  // ten minutes in a second
    f.site.answer("/noaa", [](const Asked&) { return Answered{500, ""}; });
    for (const double wait : {60, 120, 240, 480, 600, 600}) {
        CHECK(f.ask("noaa") == How::no_answer);
        about(f.wait("noaa"), wait);
        const int asked = f.site.count("/noaa");
        CHECK(f.ask("noaa") == How::no_answer);  // at once, without asking
        CHECK_EQ(f.site.count("/noaa"), asked);
        ox::wait_for(f.loop, 2000, [&] { return f.wait("noaa") <= 0; });
    }
    // An answer that makes no sense counts as none.
    f.site.answer("/noaa", "what?");
    CHECK(f.ask("noaa", false) == How::ok);
    about(f.wait("noaa"), 600);
    ox::wait_for(f.loop, 2000, [&] { return f.wait("noaa") <= 0; });
    f.begin();  // and a new start doesn't make it forget how often it has failed
    CHECK(f.ask("noaa", false) == How::ok);
    about(f.wait("noaa"), 600);
    ox::wait_for(f.loop, 2000, [&] { return f.wait("noaa") <= 0; });
    CHECK(f.ask("noaa") == How::ok);
    f.site.answer("/noaa", [](const Asked&) { return Answered{500, ""}; });
    ox::wait_for(f.loop, 2000, [&] { return f.wait("noaa") <= 0; });
    f.ask("noaa");
    about(f.wait("noaa"), 60);  // from the beginning again
}

void refused() {
    Fetching f(1);
    f.site.answer("/spothole", [](const Asked&) { return Answered{403, ""}; });
    CHECK(f.ask("spothole") == How::refused);
    about(f.wait("spothole"), 3600);
    f.site.answer("/hamqth", [](const Asked&) { return Answered{429, "", "Retry-After: 5000\r\n"}; });
    CHECK(f.ask("hamqth") == How::no_answer);
    about(f.wait("hamqth"), 5000);
    f.begin();
    about(f.wait("spothole"), 3600);
    about(f.wait("hamqth"), 5000);
}

void without_a_network() {
    Fetching f(1);
    f.site.answer("/", "ok");
    f.network = false;
    CHECK(f.ask("noaa") == How::no_internet);
    CHECK_EQ(f.site.count("/"), 0);
    f.network = true;  // no pause was needed
    CHECK(f.ask("noaa") == How::ok);
    bool sent = true;
    f.network = false;
    f.fetcher->send_packet("psk_reporter_in", "x", [&](bool s) { sent = s; });
    CHECK(ox::wait_for(f.loop, 2000, [&] { return !sent; }));
    CHECK_EQ(f.site.packets().size(), 0u);

    // Nobody has set the clock, so no certificate would be right.
    FastTime old(3600, 1);
    const Clock unset = old.clock();
    Fetcher fetcher(f.loop, unset, f.memory,
                    {Pretend{f.site.port()}.sites(), f.site.port(), [] { return true; }});
    CHECK(!fetcher.has_network());
}

void packets() {
    Fetching f(1);
    std::optional<bool> sent;
    const auto send = [&] {
        sent.reset();
        f.fetcher->send_packet("psk_reporter_in", "packet", [&](bool s) { sent = s; });
        CHECK(ox::wait_for(f.loop, 2000, [&] { return sent.has_value(); }));
        return *sent;
    };
    CHECK(send());
    CHECK(ox::wait_for(f.loop, 2000, [&] { return f.site.packets().size() == 1; }));
    CHECK_EQ(f.site.packets()[0], "packet");
    CHECK(!send());  // not for five minutes
    about(f.wait("psk_reporter_in"), 300);
}

void a_wrong_name() {
    Fetching f(1);
    bool thrown = false;
    try {
        f.fetcher->ask({"somewhere", "/"}, [](const Reply&) { return true; });
    } catch (const std::out_of_range&) {
        thrown = true;
    }
    CHECK(thrown);
}

// It goes while a question is under way, and nobody is called any more.
void ended_in_the_middle() {
    Fetching f(1);
    f.site.answer("/noaa", [](const Asked&) { return Answered{200, "late", "", 5000}; });
    bool called = false;
    f.fetcher->ask({"noaa", "/x"}, [&](const Reply&) { return called = true; });
    CHECK(ox::wait_for(f.loop, 2000, [&] { return f.site.count("/noaa") == 1; }));
    const auto began = std::chrono::steady_clock::now();
    f.fetcher.reset();
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(3));
    ox::wait_for(f.loop, 100);
    CHECK(!called);
}
}  // namespace

int main() {
    addresses();
    one_question();
    too_much_and_too_little();
    redirects();
    sent_once();
    only_the_internet();
    not_too_often();
    pauses_grow();
    refused();
    without_a_network();
    packets();
    a_wrong_name();
    ended_in_the_middle();
    return checks_failed();
}
