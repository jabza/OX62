#include "fetch.hpp"

#include <curl/curl.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <list>
#include <mutex>
#include <thread>

#include "common/log.hpp"

namespace ox::system {
namespace {
constexpr size_t longest_text = 2 << 20;
constexpr long connect_s = 20, silent_s = 30;
constexpr auto progress_every = std::chrono::milliseconds(500);
}  // namespace

struct Fetch::Shared {
    Shared(Loop& loop, Request request) : loop(loop), request(std::move(request)) {}
    Loop& loop;
    Request request;
    OnProgress progress;
    OnDone done;
    std::thread thread;
    // The thread keeps this while it uses the loop or the file, and once stop is set it uses neither.
    std::mutex mutex;
    std::atomic<bool> stop{false}, ended{false};

    CURL* curl = nullptr;
    int fd = -1;
    curl_off_t had = 0;
    bool begun = false, enough = false;
    Fetched out;
    std::chrono::steady_clock::time_point told{};

    ~Shared() {
        if (thread.joinable()) thread.join();
    }
    void tell(std::function<void()> fn);
    size_t take(const char* data, size_t size);
    int look(curl_off_t of, curl_off_t got);
    void run();
};

// curl looks once a second whether to stop, and not at all while it waits for an address from the DNS, which
// can take half a minute. The loop can't stand still for that, so whatever still runs when it's stopped ends
// by itself in here, and is cleared away with the next request or at the end of the program.
std::list<std::shared_ptr<Fetch::Shared>>& Fetch::ending() {
    static std::list<std::shared_ptr<Shared>> all;
    return all;
}

void Fetch::Shared::tell(std::function<void()> fn) {
    const std::lock_guard lock(mutex);
    if (!stop) loop.post(std::move(fn));
}

size_t Fetch::Shared::take(const char* data, size_t size) {
    const std::lock_guard lock(mutex);
    if (stop) return 0;
    if (request.piece) {
        enough = !request.piece(data, size);
        return enough ? 0 : size;
    }
    if (request.file.empty()) {
        if (out.text.size() + size > longest_text) return 0;
        out.text.append(data, size);
        return size;
    }
    if (!begun) {
        begun = true;
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        // 206 goes on from where we were. Anything else starts at the beginning.
        if (status != 206 && ftruncate(fd, had = 0)) return 0;
    }
    return ::write(fd, data, size) == static_cast<ssize_t>(size) ? size : 0;
}

int Fetch::Shared::look(curl_off_t of, curl_off_t got) {
    if (stop) return 1;
    const auto now = std::chrono::steady_clock::now();
    if (now - told < progress_every || got == 0) return 0;
    told = now;
    tell([self = progress, a = double(had + got), b = of > 0 ? double(had + of) : 0.0] { self(a, b); });
    return 0;
}

void Fetch::Shared::run() {
    curl = curl_easy_init();
    if (!curl) return;
    if (!request.file.empty()) {
        fd = open(request.file.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
        struct stat s {};
        if (fd < 0 || fstat(fd, &s)) return;
        had = s.st_size;
    }
    char error[CURL_ERROR_SIZE] = "";
    curl_easy_setopt(curl, CURLOPT_URL, request.url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "OX62/" OX62_VERSION);
    // Where it leads may not be less safe than where it began.
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, request.url.starts_with("https:") ? "https" : "http");
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, request.url.starts_with("https:") ? "https" : "http");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_PROXY, "");
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, connect_s);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, silent_s);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error);
    if (had > 0) curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, had);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, this);
    curl_easy_setopt(
        curl, CURLOPT_WRITEFUNCTION, +[](char* data, size_t one, size_t n, void* self) {
            return static_cast<Shared*>(self)->take(data, one * n);
        });
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, this);
    curl_easy_setopt(
        curl, CURLOPT_XFERINFOFUNCTION,
        +[](void* self, curl_off_t of, curl_off_t got, curl_off_t, curl_off_t) {
            return static_cast<Shared*>(self)->look(of, got);
        });
    const CURLcode r = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &out.status);
    out.ok = r == CURLE_OK || enough;
    if (!out.ok && !stop)
        log_warning(std::string("The internet: ") + (*error ? error : curl_easy_strerror(r)));
    curl_easy_cleanup(curl);
    if (fd >= 0) {
        if (out.ok) out.ok = fsync(fd) == 0;
        close(fd);
    }
}

Fetch::Fetch(Loop& loop, Request request, OnProgress progress, OnDone done)
    : shared_(std::make_shared<Shared>(loop, std::move(request))) {
    static const bool ready = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    (void)ready;
    ending().remove_if([](const auto& s) { return s->ended.load(); });
    // What was posted before this was destroyed may still be waiting in the loop.
    std::weak_ptr<Shared> alive = shared_;
    shared_->progress = [alive, progress](double got, double of) {
        const auto self = alive.lock();
        if (self && !self->stop && progress) progress(got, of);
    };
    shared_->done = [alive, done](const Fetched& f) {
        const auto self = alive.lock();
        if (self && !self->stop) done(f);
    };
    shared_->thread = std::thread([s = shared_.get()] {
        s->run();
        s->ended = true;
        s->tell([done = s->done, out = std::move(s->out)] { done(out); });
    });
}

Fetch::~Fetch() {
    {
        const std::lock_guard lock(shared_->mutex);
        shared_->stop = true;
    }
    if (!shared_->ended) ending().push_back(std::move(shared_));
}
}  // namespace ox::system
