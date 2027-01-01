#include "control.hpp"

#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <stdexcept>

#include "common/paths.hpp"
#include "glide.hpp"
#include "letters.hpp"
#include "moment.hpp"

namespace ox {
Control::Control(Loop& loop, Display& display, std::string pictures)
    : loop_(loop), display_(display), pictures_(std::move(pictures)) {
    const std::string path = paths::run("screen");
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::filesystem::create_directories(pictures_);
    unlink(path.c_str());
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (path.size() >= sizeof address.sun_path) throw std::runtime_error("Too long: " + path);
    path.copy(address.sun_path, path.size());
    listening_ = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (bind(listening_, reinterpret_cast<sockaddr*>(&address), sizeof address) || listen(listening_, 1))
        throw std::runtime_error("Can't listen at " + path);
    accept_ = loop_.watch(listening_, EPOLLIN, [this](uint32_t) {
        const int next = accept4(listening_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (next < 0) return;
        if (client_ >= 0) {
            loop_.cancel(watch_);
            close(client_);
        }
        client_ = next;
        typed_.clear();
        watch_ = loop_.watch(client_, EPOLLIN, [this](uint32_t) { read(); });
    });
    // From before the first picture, so that what moves is always at the same place, however busy the
    // computer is.
    if (std::getenv("OX62_STILL")) {
        stand_still();
        display_.touched_now();  // the real clock was at another time
        Glide::in_tests(false);
    }
}

Control::~Control() {
    for (const auto id : {accept_, watch_, waiting_}) loop_.cancel(id);
    if (client_ >= 0) close(client_);
    close(listening_);
}

void Control::answer(const std::string& text) {
    const std::string line = text + "\n";
    if (client_ >= 0 && write(client_, line.data(), line.size()) < 0) perror("control");
}

void Control::read() {
    char buffer[4096];
    const ssize_t size = ::read(client_, buffer, sizeof buffer);
    if (size <= 0) {
        loop_.cancel(watch_);
        close(client_);
        client_ = -1;
        return;
    }
    typed_.append(buffer, size_t(size));
    for (size_t end; (end = typed_.find('\n')) != typed_.npos;) {
        const std::string line = typed_.substr(0, end);
        typed_.erase(0, end + 1);
        std::string reply;
        try {
            reply = obey(line);
        } catch (const std::exception& error) {
            reply = std::string("no: ") + error.what();
        }
        if (!reply.empty()) answer(reply);
    }
}

std::string Control::obey(const std::string& line) {
    std::istringstream words(line);
    std::string what, first;
    words >> what >> first;
    if (what == "glide") {
        Glide::in_tests(first == "on");
    } else if (what == "pass") {
        pass(uint32_t(std::stoul(first)));
    } else if (what == "turn") {
        const auto knob = knob_named(first);
        int clicks = 0;
        if (!knob || !(words >> clicks)) return "no: " + line;
        display_.hands().turn(*knob, clicks);
    } else if (what == "type") {
        for (std::string rest = line.substr(5); !rest.empty();) display_.hands().type(take_letter(rest));
    } else if (what == "usb") {
        // "usb 1a86:e026 272": a key of that device goes down. No number: it's there. "usb 1a86:e026 18 e":
        // and that key has a letter on it.
        display_.pretend_usb_key = true;
        std::string letter;
        if (int code = 0; words >> code && !display_.hands().usb_key(first, code) && words >> letter)
            display_.hands().type(take_letter(letter));
        display_.changed();
    } else if (what == "keyboard") {  // "on" pretends that one is plugged in
        display_.pretend_keyboard = first == "on";
        display_.changed();
    } else if (what == "press" || what == "hold" || what == "down" || what == "up") {
        const auto key = key_named(first);
        if (!key) return "no: " + line;
        if (what == "hold") {
            display_.press(Press::by_hand(*key, How::hold));
        } else {
            if (what != "up") display_.hands().key(*key, true);
            if (what != "down") display_.hands().key(*key, false);
        }
    } else if (what == "says") {  // the message or the card over the screen, or nothing
        const std::string wanted = line.size() > 5 ? line.substr(5) : "", said = display_.words_over();
        if (said != wanted) return "no: it says \"" + said + "\"";
    } else if (what == "shows") {  // "screen 70", "rain 20", "dark 0": with how much light
        const auto now = display_.shows();
        const std::string shown = (now == LeftAlone::Shows::rain   ? "rain "
                                   : now == LeftAlone::Shows::dark ? "dark "
                                                                   : "screen ") +
                                  std::to_string(display_.light());
        if ("shows " + shown != line) return "no: it shows " + shown;
    } else if (what == "picture") {
        save_png(pictures_ + "/" + first + ".png", display_.picture());
    } else if (what == "rest") {  // answers when nothing has changed for a while
        rested_ = 0;
        loop_.cancel(waiting_);
        waiting_ = loop_.every(Millis(10), [this] {
            rested_ = display_.resting() ? rested_ + 1 : 0;
            if (rested_ < 8) return;
            loop_.cancel(waiting_);
            waiting_ = 0;
            answer("ok");
        });
        return "";
    } else {
        return "no: " + line;
    }
    return "ok";
}
}  // namespace ox
