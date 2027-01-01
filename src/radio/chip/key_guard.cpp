#include "key_guard.hpp"

#include <poll.h>
#include <sched.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>

#include "common/log.hpp"

namespace ox::chip {
namespace {
// Room for one file descriptor beside a message. The one byte says whether the key is down.
struct Message {
    explicit Message(char* what) : part{what, 1} {
        header.msg_iov = &part;
        header.msg_iovlen = 1;
    }
    iovec part;
    msghdr header{};
    alignas(cmsghdr) char room[CMSG_SPACE(sizeof(int))]{};
};

// The child of a program with threads may only use system calls, so nothing here takes memory or a lock.
[[noreturn]] void watch(int from, KeyGuard::LetGo let_go) {
    prctl(PR_SET_NAME, "ox62-key-guard");
    // Holding on to the rest would keep doors open that the program believes are shut.
    if (from != 3) dup2(from, 3);
    close_range(4, ~0u, 0);
    sched_param first{};
    first.sched_priority = 61;
    sched_setscheduler(0, SCHED_FIFO, &first);
    int pins = -1;
    while (true) {
        pollfd p{3, POLLIN, 0};
        const int n = poll(&p, 1, pins < 0 ? -1 : int(KeyGuard::patience.count()));
        if (n < 0 && errno == EINTR) continue;
        char down = 0;
        Message m(&down);
        m.header.msg_control = m.room;
        m.header.msg_controllen = sizeof m.room;
        const bool news = n > 0 && recvmsg(3, &m.header, MSG_CMSG_CLOEXEC) > 0;
        if (!news && pins >= 0) let_go(pins);
        if (pins >= 0) close(pins);
        pins = -1;
        if (n > 0 && !news) _exit(0);  // the program is gone
        const cmsghdr* c = news ? CMSG_FIRSTHDR(&m.header) : nullptr;
        if (c && c->cmsg_type == SCM_RIGHTS) std::memcpy(&pins, CMSG_DATA(c), sizeof pins);
    }
}
}  // namespace

KeyGuard::KeyGuard(LetGo let_go) {
    int ends[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, ends) == 0) {
        pid_ = fork();
        if (pid_ == 0) watch(ends[1], let_go);
        close(ends[1]);
        to_ = ends[0];
    }
    if (pid_ < 0) log_error("Nobody watches the Morse key: " + std::string(std::strerror(errno)));
}

KeyGuard::~KeyGuard() {
    if (to_ >= 0) close(to_);
    if (pid_ > 0) waitpid(pid_, nullptr, 0);
}

bool KeyGuard::tell(int pins) const {
    char down = pins >= 0;
    Message m(&down);
    if (down) {
        m.header.msg_control = m.room;
        m.header.msg_controllen = sizeof m.room;
        cmsghdr* c = CMSG_FIRSTHDR(&m.header);
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_RIGHTS;
        c->cmsg_len = CMSG_LEN(sizeof pins);
        std::memcpy(CMSG_DATA(c), &pins, sizeof pins);
    }
    return to_ >= 0 && sendmsg(to_, &m.header, MSG_NOSIGNAL | MSG_DONTWAIT) > 0;
}
}  // namespace ox::chip
