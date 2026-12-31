// What terminal@.service starts, as the user ox62, when Display opens a command line. The connection to
// Display is its standard input, and brings the end of a terminal. This makes it its own and becomes the
// login shell.
#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <string>

// The one terminal end that came, or -1. Nothing else is taken: not the side Display keeps, not a real serial
// line, and not two.
static int receive(int from) {
    pollfd waiting{from, POLLIN, 0};
    if (poll(&waiting, 1, 5000) != 1) return -1;
    char byte;
    iovec data{&byte, 1};
    alignas(cmsghdr) char room[CMSG_SPACE(sizeof(int))] = {};
    msghdr message{};
    message.msg_iov = &data;
    message.msg_iovlen = 1;
    message.msg_control = room;
    message.msg_controllen = sizeof room;
    if (recvmsg(from, &message, MSG_CMSG_CLOEXEC) != 1 || message.msg_flags & (MSG_CTRUNC | MSG_TRUNC))
        return -1;
    const cmsghdr* part = CMSG_FIRSTHDR(&message);
    if (!part || part->cmsg_level != SOL_SOCKET || part->cmsg_type != SCM_RIGHTS ||
        part->cmsg_len != CMSG_LEN(sizeof(int)))
        return -1;
    int end;
    std::memcpy(&end, CMSG_DATA(part), sizeof end);
    struct stat what;
    constexpr unsigned first = 136, last = 143;  // the kernel's numbers for these ends, in its devices.txt
    if (fstat(end, &what) || !S_ISCHR(what.st_mode) || major(what.st_rdev) < first ||
        major(what.st_rdev) > last || (fcntl(end, F_GETFL) & O_ACCMODE) != O_RDWR)
        return -1;
    return end;
}

int main() {
    const int end = receive(STDIN_FILENO);
    if (end < 0) {
        std::fputs("<4>What came wasn't one end of a terminal.\n", stderr);
        return 1;
    }
    const passwd* me = getpwuid(getuid());
    setsid();  // systemd has done this already, and then it changes nothing
    if (!me || ioctl(end, TIOCSCTTY, 0) || dup2(end, 0) || dup2(end, 1) != 1 || dup2(end, 2) != 2) {
        std::fputs("<4>The terminal can't be this program's own.\n", stderr);
        return 1;
    }
    close_range(3, ~0u, 0);
    if (chdir(me->pw_dir) && chdir("/")) return 1;

    const std::string shell = *me->pw_shell ? me->pw_shell : "/bin/sh";
    const std::string login = "-" + shell.substr(shell.rfind('/') + 1);  // the "-" is how a shell knows
    const auto set = [](const char* name, const std::string& value) { return name + ("=" + value); };
    // Nothing of what systemd says about the service. TERM is the kind that libtsm says it is. PWD, because
    // /data in the way home is a short name for /var/lib, and a shell that finds that out by itself doesn't
    // write "~" any more.
    const std::string environment[] = {set("HOME", me->pw_dir),       set("PWD", me->pw_dir),
                                       set("USER", me->pw_name),      set("LOGNAME", me->pw_name),
                                       set("SHELL", shell),           set("PATH", "/usr/bin:/usr/sbin"),
                                       set("TERM", "xterm-256color"), set("LANG", "C.UTF-8")};
    const char* list[std::size(environment) + 1] = {};
    for (size_t i = 0; i < std::size(environment); ++i) list[i] = environment[i].c_str();
    execle(shell.c_str(), login.c_str(), nullptr, list);
    std::perror(shell.c_str());
    return 1;
}
