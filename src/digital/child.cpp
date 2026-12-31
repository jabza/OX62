#include "child.hpp"

#include <fcntl.h>
#include <signal.h>
#include <sys/epoll.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <system_error>
#include <utility>

namespace ox::digital {
namespace {
constexpr int nice = 10;

void must(int r, const char* what) {
    if (r < 0) throw std::system_error(errno, std::generic_category(), what);
}

// Only what is safe between fork and exec, as other threads may hold any lock.
[[noreturn]] void become(char* const* words, char* const* environment, int in, int out, pid_t parent) {
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    if (getppid() != parent) _exit(127);  // it died before that
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, nullptr);
    signal(SIGPIPE, SIG_DFL);
    setpriority(PRIO_PROCESS, 0, nice);
    if (dup2(in, 0) >= 0 && dup2(out, 1) >= 0) execve(words[0], words, environment);
    _exit(127);
}

std::vector<char*> pointers(const std::vector<std::string>& words) {
    std::vector<char*> p;
    for (const std::string& w : words) p.push_back(const_cast<char*>(w.c_str()));
    p.push_back(nullptr);
    return p;
}
}  // namespace

Child::Child(Loop& loop, const std::vector<std::string>& words, const std::vector<std::string>& more,
             Said said, Ended ended)
    : loop_(loop), said_(std::move(said)), ended_(std::move(ended)) {
    signal(SIGPIPE, SIG_IGN);  // when it ends while we write, write() says so
    if (access(words.at(0).c_str(), X_OK)) throw std::system_error(errno, std::generic_category(), words[0]);
    int in[2], out[2];
    must(pipe2(in, O_CLOEXEC), "pipe");
    must(pipe2(out, O_CLOEXEC), "pipe");
    std::vector<char*> arguments = pointers(words), environment = pointers(more);
    environment.pop_back();
    for (char** e = environ; *e; ++e) environment.push_back(*e);
    environment.push_back(nullptr);
    const pid_t parent = getpid();
    pid_ = fork();
    if (pid_ == 0) become(arguments.data(), environment.data(), in[0], out[1], parent);
    const int failed = pid_ < 0 ? errno : 0;
    close(in[0]);
    close(out[1]);
    in_ = in[1];
    from_ = out[0];
    if (failed) {
        close(in_);
        close(from_);
        throw std::system_error(failed, std::generic_category(), "fork");
    }
    fcntl(in_, F_SETFL, O_NONBLOCK);
    fcntl(from_, F_SETFL, O_NONBLOCK);
    process_ = static_cast<int>(syscall(SYS_pidfd_open, pid_, 0));
    fcntl(process_, F_SETFD, FD_CLOEXEC);
    reading_ = loop_.watch(from_, EPOLLIN, [this](uint32_t) { read(); });
    watching_ = loop_.watch(process_, EPOLLIN, [this](uint32_t) { over(); });
}

Child::~Child() {
    loop_.cancel(writing_);
    loop_.cancel(reading_);
    loop_.cancel(watching_);
    if (pid_) {
        kill(pid_, SIGKILL);
        waitpid(pid_, nullptr, 0);
    }
    for (int fd : {in_, from_, process_})
        if (fd >= 0) close(fd);
}

void Child::write(std::span<const char> bytes) {
    if (in_ < 0) return;
    out_.insert(out_.end(), bytes.begin(), bytes.end());
    push();
}

void Child::no_more() {
    last_ = true;
    push();
}

void Child::push() {
    size_t done = 0;
    bool broken = false;
    while (in_ >= 0 && done < out_.size() && !broken) {
        const ssize_t n = ::write(in_, out_.data() + done, out_.size() - done);
        if (n >= 0) done += static_cast<size_t>(n);
        if (n < 0 && errno == EAGAIN) break;
        broken = n < 0 && errno != EINTR;
    }
    out_.erase(out_.begin(), out_.begin() + static_cast<ptrdiff_t>(done));
    if (broken) out_.clear();  // it has closed its end, and over() comes in a moment
    if (!out_.empty() && !writing_) writing_ = loop_.watch(in_, EPOLLOUT, [this](uint32_t) { push(); });
    if (out_.empty()) loop_.cancel(std::exchange(writing_, 0));
    if (in_ >= 0 && out_.empty() && (last_ || broken)) close(std::exchange(in_, -1));
}

void Child::read() {
    char piece[16384];
    const ssize_t n = ::read(from_, piece, sizeof piece);
    if (n > 0) return said_({piece, static_cast<size_t>(n)});
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
    loop_.cancel(std::exchange(reading_, 0));
}

void Child::over() {
    // What it said last comes first. It may be deleted from inside, so it isn't read after ended_.
    while (reading_) {
        char piece[16384];
        const ssize_t n = ::read(from_, piece, sizeof piece);
        if (n <= 0) break;
        said_({piece, static_cast<size_t>(n)});
    }
    int status = 0;
    waitpid(std::exchange(pid_, 0), &status, 0);
    loop_.cancel(std::exchange(watching_, 0));
    const Ended ended = std::move(ended_);
    if (WIFSIGNALED(status)) return ended("it was stopped by signal " + std::to_string(WTERMSIG(status)));
    ended("it ended with " + std::to_string(WEXITSTATUS(status)));
}
}  // namespace ox::digital
