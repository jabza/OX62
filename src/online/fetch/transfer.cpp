#include "transfer.hpp"

#include <arpa/inet.h>
#include <curl/curl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <unistd.h>

#include "address.hpp"

namespace ox::online {
namespace {
constexpr long connect_s = 15, all_s = 60;
constexpr long slow_bytes = 100, slow_s = 20;
constexpr long most_wait_s = 86400;

// Who we are, and not a word about who uses the radio.
constexpr char our_name[] = "OX62/" OX62_VERSION;

struct Transfer {
    std::string body;
    size_t most;
    bool too_long = false;
    uint16_t pretend_port;
    const std::atomic<bool>& ending;
};

size_t on_data(char* data, size_t, size_t n, void* user) {
    auto& t = *static_cast<Transfer*>(user);
    if (t.body.size() + n > t.most) {
        t.too_long = true;
        return 0;
    }
    t.body.append(data, n);
    return n;
}

int on_progress(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    return static_cast<Transfer*>(user)->ending ? 1 : 0;
}

bool is_pretend(const sockaddr& address, uint16_t port) {
    const auto& in = reinterpret_cast<const sockaddr_in&>(address);
    return port != 0 && address.sa_family == AF_INET && ntohl(in.sin_addr.s_addr) == INADDR_LOOPBACK &&
           ntohs(in.sin_port) == port;
}

bool may_go_to(const sockaddr& address, uint16_t pretend_port) {
    return pretend_port ? is_pretend(address, pretend_port) : is_public(address);
}

// curl asks here for every connection, also for one that a redirect leads to. It's the address itself that is
// looked at, so a name can't hide it.
curl_socket_t on_connect(void* user, curlsocktype, curl_sockaddr* to) {
    const auto& t = *static_cast<Transfer*>(user);
    if (!may_go_to(to->addr, t.pretend_port)) return CURL_SOCKET_BAD;
    return socket(to->family, to->socktype | SOCK_CLOEXEC, to->protocol);
}

How how_of(CURLcode code, long status, bool too_long) {
    if (too_long) return How::no_answer;
    if (code == CURLE_COULDNT_RESOLVE_HOST) return How::no_internet;
    if (code != CURLE_OK) return How::no_answer;
    if (status >= 200 && status < 300) return How::ok;
    // 408 and 429: too slow, too often. The rest of 400 to 499 stays wrong however often it's asked.
    return status >= 400 && status < 500 && status != 408 && status != 429 ? How::refused : How::no_answer;
}
}  // namespace

struct Line::Parts {
    CURL* curl = curl_easy_init();
    int packets = -1;  // the socket for packets. It stays the same, as PSK Reporter wants it
};

Line::Line() : parts_(std::make_unique<Parts>()) {}

Line::~Line() {
    curl_easy_cleanup(parts_->curl);
    if (parts_->packets >= 0) close(parts_->packets);
}

Reply Line::ask(const Request& request, const std::atomic<bool>& ending) {
    CURL* c = parts_->curl;
    Transfer t{{}, request.most, false, request.pretend_port, ending};
    curl_easy_reset(c);
    const char* only = request.pretend_port ? "http" : "https";
    curl_easy_setopt(c, CURLOPT_URL, request.address.c_str());
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, only);
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, only);
    curl_easy_setopt(c, CURLOPT_PROXY, "");  // whatever the environment says
    curl_easy_setopt(c, CURLOPT_USERAGENT, our_name);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_QUICK_EXIT, 1L);  // doesn't wait for a name that nobody answers for
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, connect_s);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, all_s);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, slow_bytes);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, slow_s);
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");  // packed in any way curl can unpack
    curl_easy_setopt(c, CURLOPT_OPENSOCKETFUNCTION, on_connect);
    curl_easy_setopt(c, CURLOPT_OPENSOCKETDATA, &t);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &t);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, on_progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &t);

    curl_slist* headers = nullptr;
    for (const std::string& h : request.headers) headers = curl_slist_append(headers, h.c_str());
    if (request.type.empty() && request.headers.empty() && !request.has_password) {
        curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(c, CURLOPT_MAXREDIRS, 3L);
    }
    if (!request.type.empty()) {
        // On a connection that the site has closed meanwhile curl would send it a second time by itself.
        curl_easy_setopt(c, CURLOPT_FRESH_CONNECT, 1L);
        headers = curl_slist_append(headers, ("Content-Type: " + request.type).c_str());
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, static_cast<long>(request.body.size()));
        curl_easy_setopt(c, CURLOPT_COPYPOSTFIELDS, request.body.c_str());
    }
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
    const CURLcode code = curl_easy_perform(c);
    curl_slist_free_all(headers);

    Reply r;
    curl_off_t wait = 0;
    long sent = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &r.status);
    curl_easy_getinfo(c, CURLINFO_RETRY_AFTER, &wait);
    curl_easy_getinfo(c, CURLINFO_REQUEST_SIZE, &sent);
    r.went = sent > 0;
    r.how = how_of(code, r.status, t.too_long);
    r.wait_s = r.how == How::ok ? 0 : static_cast<long>(std::min<curl_off_t>(wait, most_wait_s));
    if (code == CURLE_OK) r.body = std::move(t.body);
    return r;
}

bool Line::send_packet(const std::string& address, const std::string& bytes, uint16_t pretend_port) {
    const std::string place = address.substr(address.find("//") + 2);  // udp://NAME:PORT
    const size_t colon = place.rfind(':');
    addrinfo want{}, *found = nullptr;
    want.ai_family = AF_INET;  // one family, so that it's always the same socket
    want.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(place.substr(0, colon).c_str(), place.substr(colon + 1).c_str(), &want, &found) != 0)
        return false;
    bool sent = false;
    if (may_go_to(*found->ai_addr, pretend_port)) {
        if (parts_->packets < 0)
            parts_->packets = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        sent = sendto(parts_->packets, bytes.data(), bytes.size(), 0, found->ai_addr, found->ai_addrlen) ==
               static_cast<ssize_t>(bytes.size());
    }
    freeaddrinfo(found);
    return sent;
}
}  // namespace ox::online
