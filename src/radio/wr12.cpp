#include "wr12.hpp"

#include <fcntl.h>
#include <poll.h>
#include <sys/epoll.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <utility>

#include "common/log.hpp"
#include "common/paths.hpp"

namespace ox::radio {
using namespace std::chrono_literals;

namespace {
const std::string bypass_on = "AT+BYPASS=1", bypass_off = "AT+BYPASS=0", are_you_there = "AT+AYT";
// All of it has to be answered with OK, but for the first: that one is there so that a WR12 which was left
// out of its bypass goes back at once, whatever it says to it. Only the last counts as an answer.
const std::array<std::string, 8> set_up{bypass_on,          "AT+INIT",        "AT+LNAGAIN=15",
                                        "AT+VGAGAIN=0",     "AT+MIXERGAIN=0", "AT+LNAAGCENA=1",
                                        "AT+MIXERAGCENA=1", bypass_on};

constexpr auto look_every = 500ms;
constexpr auto answer_time = 500ms;
constexpr auto line_rests = 10ms;  // it is deaf for 2 ms after it said something
constexpr auto relay_time = 50ms;
constexpr auto between_steps = 100ms;
constexpr auto ask_every = 1000ms;
constexpr auto refused_again = 1000ms;
// An answer that takes longer than this never comes. Everything about late answers rests on it.
constexpr auto forgotten = 3000ms;
// After being pulled out it may only have started again, and be back in a moment.
constexpr auto really_gone = 3000ms;
constexpr Millis first_wait = forgotten, longest_wait = 30s;
constexpr auto works_again = 10min;
constexpr int too_often = 3;
constexpr size_t too_many_bytes = 1000;  // more than any answer
constexpr size_t endless = 65'536;

std::string line_of(const std::string& path) {
    std::ifstream file(path);
    std::string line;
    std::getline(file, line);
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
    return line;
}

int open_port(const std::string& path) {
    const int fd = ::open(path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return -1;
    termios t{};
    if (::tcgetattr(fd, &t) == 0) {
        ::cfmakeraw(&t);
        ::cfsetspeed(&t, B115200);
        t.c_cflag |= CLOCAL | CREAD;
        t.c_cflag &= ~static_cast<tcflag_t>(CSTOPB | CRTSCTS);
        t.c_cc[VMIN] = 1;  // so that nothing to read is EAGAIN, and 0 bytes only that it was unplugged
        t.c_cc[VTIME] = 0;
        ::tcsetattr(fd, TCSANOW, &t);
    }
    ::tcflush(fd, TCIOFLUSH);
    return fd;
}

// Splits what comes into lines and hands on those that are an answer. It may send our own words back first,
// and ends its lines with either sign or both.
template <class Fn>
void answers_in(const char* bytes, size_t n, std::string& line, Fn fn) {
    for (size_t i = 0; i < n; ++i) {
        if (bytes[i] != '\r' && bytes[i] != '\n') {
            if (line.size() < 200) line += bytes[i];
            continue;
        }
        const bool error = line.find("ERROR") != line.npos;
        if (error || line.find("OK") != line.npos) fn(!error);
        line.clear();
    }
}

// The last thing before we end, without the loop. Older commands may still have their answers coming, so it
// is said until there is one more than those. True when it surely heard one of ours.
bool say_bypass_now(int fd, size_t older) {
    const auto wait = [fd](Millis time) {
        pollfd p{fd, POLLIN, 0};
        return ::poll(&p, 1, static_cast<int>(time.count())) > 0;
    };
    char bytes[512];
    std::string line;
    size_t answers = 0;
    bool last = false;
    for (size_t tries = 0; tries < older + 3 && answers <= older; ++tries) {
        for (int i = 0; i < 5 && wait(line_rests); ++i)
            if (::read(fd, bytes, sizeof bytes) <= 0) return false;
        const std::string words = bypass_on + "\r\n";
        if (::write(fd, words.data(), words.size()) != static_cast<ssize_t>(words.size())) return false;
        size_t heard = 0;
        const size_t before = answers;
        const auto until = Wr12::Clock::now() + 200ms;
        while (answers == before && heard < too_many_bytes && Wr12::Clock::now() < until) {
            if (!wait(20ms)) continue;
            const ssize_t n = ::read(fd, bytes, sizeof bytes);
            if (n <= 0) return false;
            heard += static_cast<size_t>(n);
            answers_in(bytes, static_cast<size_t>(n), line, [&](bool ok) {
                ++answers;
                last = ok;
            });
        }
        if (heard >= too_many_bytes) return false;
    }
    return answers > older && last;
}
}  // namespace

bool needs_wr12(int64_t hz) {
    return (hz > 55'000'000 && hz < 87'500'000) || (hz > 137'000'000 && hz <= 1'000'000'000);
}

Wr12::Places Wr12::places() {
    const char* root = std::getenv("OX62_ROOT");
    const std::string under = root ? root : "";
    return {under + "/sys/class/tty", under + "/dev", paths::run("wr12-out")};
}

Wr12::Wr12(Loop& loop, Places places, std::function<bool()> chip_is_shut, std::function<void()> changed)
    : loop_(loop),
      places_(std::move(places)),
      chip_is_shut_(std::move(chip_is_shut)),
      changed_(std::move(changed)) {
    std::error_code e;
    out_ = std::filesystem::exists(places_.mark, e);
    if (out_) log_warning("The WR12 may still be out of its bypass from before");
    look();
    tick_ = loop_.every(look_every, [this] { look(); });
}

Wr12::~Wr12() {
    loop_.cancel(tick_);
    loop_.cancel(telling_);
    if (fd_ >= 0 && out_ && say_bypass_now(fd_, unanswered_.size())) mark(false);
    close();
}

// ---- Which one is plugged in

std::vector<Wr12::Device> Wr12::devices(const std::string& tty) {
    std::vector<Device> found;
    std::error_code e;
    for (const auto& entry : std::filesystem::directory_iterator(tty, e)) {
        const std::string port = entry.path().filename(), usb = tty + "/" + port + "/device/../";
        if (!port.starts_with("ttyACM") || line_of(usb + "idVendor") != "0483" ||
            line_of(usb + "idProduct") != "5740")
            continue;
        const std::string serial = line_of(usb + "serial"), product = line_of(usb + "product");
        found.push_back({port, serial.empty() && product.empty() ? "nameless" : serial + " " + product});
    }
    std::sort(found.begin(), found.end(), [](const Device& a, const Device& b) { return a.port < b.port; });
    return found;
}

void Wr12::begin(std::map<std::string, bool> answers, bool was_out) {
    began_ = true;
    out_ = out_ || was_out;
    Wr12::answers(std::move(answers));
}

void Wr12::answers(std::map<std::string, bool> answers) {
    answers_ = std::move(answers);
    look();
}

void Wr12::look() {
    const auto now = Clock::now();
    const std::vector<Device> found = devices(places_.tty);
    const Device *one = nullptr, *unknown = nullptr;
    status_.others.clear();
    for (const Device& d : found) {
        const auto it = answers_.find(d.id);
        if (it == answers_.end())
            unknown = unknown ? unknown : &d;
        else if (it->second)
            one = one ? one : &d;
        else {
            status_.others.push_back(d.port);
            other_id_ = d.id;
        }
    }
    // Pulled out and another one put in between two looks, or a person said that it isn't one after all.
    if (fd_ >= 0 && (!one || one->port != status_.port)) unplugged();
    status_.there = !found.empty();
    status_.asks = began_ && unknown;
    status_.one = began_ && one;
    if (unknown) asked_id_ = unknown->id;
    if (one) id_ = one->id;

    if (!began_ || !one) {
        troubles_ = 0;
        open_at_ = {};
    } else if (fd_ < 0 && now >= open_at_) {
        status_.port = one->port;
        if (!open(*one)) trouble("its port can't be opened");
    }
    if (one || !out_) {
        gone_since_ = {};
        lost_ = false;
    } else if (gone_since_ == Clock::time_point{}) {
        gone_since_ = now;
    } else if (began_ && now - gone_since_ >= really_gone) {
        lost_ = true;
    }
    tell();
}

std::string Wr12::id() const {
    return status_.asks ? asked_id_ : status_.one ? id_ : status_.there ? other_id_ : "";
}

bool Wr12::open(const Device& d) {
    fd_ = open_port(places_.dev + "/" + d.port);
    if (fd_ < 0) return false;
    // The program before us may have died with a command on its way.
    if (out_) unanswered_.push_back({"", 0, Clock::now()});
    last_byte_ = {};
    last_sent_ = Clock::now();
    watch_ = loop_.watch(fd_, EPOLLIN, [this](uint32_t) { read(); });
    next();
    return true;
}

void Wr12::close() {
    loop_.cancel(watch_);
    loop_.cancel(timer_);
    timer_ = watch_ = 0;
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
    asked_.reset();
    unanswered_.clear();
    run_is_over_ = true;
    line_.clear();
    heard_.clear();
    relay_moves_until_.reset();
    ready_ = receiving_ = false;
    step_ = 0;
    hz_ = refused_hz_ = 0;
    missed_ = doubts_ = 0;
    not_yet_.clear();
}

void Wr12::unplugged() {
    close();
    in_ = false;
    status_.port.clear();
    tell();
}

// Everything that goes wrong ends here: we let go of it, wait, and begin again with the set-up. What was
// known of its relay stays known.
void Wr12::trouble(const std::string& why) {
    const auto now = Clock::now();
    if (ready_ && now - ready_since_ > works_again) troubles_ = 0;
    close();
    wait_ = ++troubles_ == 1 ? first_wait : std::min(2 * wait_, longest_wait);
    open_at_ = now + wait_;
    if (troubles_ <= 2) log_warning("The WR12: " + why);
    tell();
}

void Wr12::gone_for_good() {
    if (!status_.one) mark(false);
    look();
}

// ---- What it says

void Wr12::read() {
    char bytes[4096];
    const ssize_t n = ::read(fd_, bytes, sizeof bytes);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
    if (n <= 0) return unplugged();
    last_byte_ = Clock::now();
    bytes_ += static_cast<size_t>(n);
    if (bytes_ > endless) return trouble("it doesn't stop sending");
    answers_in(bytes, static_cast<size_t>(n), line_, [this](bool ok) { heard_.push_back(ok); });
    next();
}

// Answers come in the order of the commands, at most one for each. So this one belongs to the oldest command
// that has none, or to a later one. When that oldest is what we say now, for the first or the third time, it
// surely was heard. Otherwise we can't tell, and say it once more.
void Wr12::answered(bool ok) {
    const auto old = Clock::now() - forgotten;
    while (!unanswered_.empty() && unanswered_.front().sent < old) unanswered_.pop_front();
    if (unanswered_.empty()) return;
    const uint64_t run = unanswered_.front().run;
    unanswered_.pop_front();
    if (!asked_) return;
    const std::string command = asked_->text;
    asked_.reset();
    missed_ = 0;
    if (run != run_) return;
    run_is_over_ = true;
    took(command, ok);
}

void Wr12::took(const std::string& command, bool ok) {
    if (step_ < set_up.size()) {
        if (!ok && step_ > 0) return trouble("it said ERROR to " + command);
        if (++step_ < set_up.size()) return;
    }
    if (command.starts_with("AT+FREQ")) {
        const int64_t hz = std::stoll(command.substr(8));
        (ok ? hz_ : refused_hz_) = hz;
        return;
    }
    if (!ok) return refused(command);
    doubts_ = 0;
    not_yet_.clear();
    if (command == bypass_on) relay_moves_until_ = Clock::now() + relay_time;
    if (command == bypass_off) receiving_ = true;
}

// Whether its relay moved, nobody knows.
void Wr12::refused(const std::string& command) {
    if (++doubts_ >= too_often) return trouble("it said ERROR to " + command);
    not_yet_ = command;
    retry_at_ = Clock::now() + refused_again;
}

// ---- What we say

void Wr12::receive(std::optional<int64_t> hz) {
    if (hz == wanted_hz_) return judge();
    wanted_hz_ = hz;
    refused_hz_ = 0;
    was_shut_ = chip_is_shut_();
    next();
}

void Wr12::judge() {
    const bool shut = chip_is_shut_();
    if (shut == was_shut_) return;
    was_shut_ = shut;
    next();
}

bool Wr12::may_leave() const {
    return wanted_hz_ && chip_is_shut_();
}

// Whether this can be said without mixing up its answer with that of something older.
bool Wr12::in_step(const std::string& command) const {
    return unanswered_.empty() || (!run_is_over_ && last_said_ == command && unanswered_.front().run == run_);
}

// What to say now. Empty when there is nothing, and then `when` says until when.
std::string Wr12::wish(Clock::time_point now, Clock::time_point& when) {
    // What can wait does so until all older answers are in, or surely lost.
    const auto calmly = [&](const std::string& command, Clock::time_point time) -> std::string {
        if (!in_step(command)) time = std::max(time, unanswered_.back().sent + forgotten);
        if (now >= time) return command;
        when = time;
        return "";
    };
    if (step_ < set_up.size() && !chip_is_shut_()) {
        // It says so through judge(). Begun already: back to the start, which is into its bypass.
        when = now + look_every;
        if (step_ == 1) return "";
        step_ = 0;
    }
    if (step_ == 0) return bypass_on;
    if (step_ < set_up.size()) return calmly(set_up[step_], last_sent_ + between_steps);
    if (relay_moves_until_) {
        when = *relay_moves_until_;
        if (now < when) return "";
        relay_moves_until_.reset();
        in_ = true;
        mark(false);
        if (!ready_) ready_since_ = now;
        ready_ = true;
    }
    const bool leave = may_leave();
    std::string command;
    if (!in_ && !leave)
        command = bypass_on;
    else if (wanted_hz_ && *wanted_hz_ != hz_ && *wanted_hz_ != refused_hz_)
        command = "AT+FREQ=" + std::to_string(*wanted_hz_);
    else if (leave && !receiving_ && *wanted_hz_ == hz_)
        command = bypass_off;
    else
        return calmly(are_you_there, doubts_ ? retry_at_ : last_sent_ + ask_every);
    if (command != not_yet_ || now >= retry_at_) return command;
    when = retry_at_;
    return "";
}

void Wr12::next() {
    loop_.cancel(std::exchange(timer_, 0));
    if (fd_ < 0) return tell();
    auto now = Clock::now();
    const auto rested = last_byte_ + line_rests;
    if (now >= rested && !heard_.empty()) {
        // In the middle of something it never stops saying, OK is only a word.
        const std::vector<bool> heard = std::exchange(heard_, {});
        if (bytes_ < too_many_bytes)
            for (const bool ok : heard)
                if (fd_ >= 0) answered(ok);
    }
    if (asked_ && now >= asked_->sent + answer_time) {
        asked_.reset();
        if (++missed_ >= too_often) trouble("it doesn't answer");
    }
    if (fd_ < 0) return tell();

    Clock::time_point when = last_sent_ + answer_time;
    if (asked_) {
        if (!heard_.empty()) when = std::min(when, rested);
    } else if (now < rested && now < when) {
        when = std::min(when, rested);
    } else if (const std::string command = wish(now, when); !command.empty()) {
        say(command);
        if (fd_ < 0) return tell();
        when = last_sent_ + answer_time;
    }
    now = Clock::now();
    const auto time = std::max(std::chrono::ceil<Millis>(when - now), Millis(1));
    timer_ = loop_.after(time, [this] {
        timer_ = 0;
        next();
    });
    tell();
}

// The only function that says anything to it, but for the last words.
void Wr12::say(const std::string& command) {
    if (command == bypass_off || command == set_up[1]) {
        // The one place where it can leave its bypass, so both are looked at once more.
        if (!chip_is_shut_()) return;
        if (!mark(true)) return refused(command);
        in_ = false;
    }
    if (command == bypass_on) receiving_ = false;
    if (run_is_over_ || command != last_said_) ++run_;
    run_is_over_ = false;
    last_said_ = command;
    last_sent_ = Clock::now();
    asked_ = Command{command, run_, last_sent_};
    unanswered_.push_back(*asked_);
    bytes_ = 0;
    line_.clear();
    const std::string words = command + "\r\n";
    // Too little room is as good as no answer. Anything else is that it was pulled out.
    if (::write(fd_, words.data(), words.size()) < 0 && errno != EAGAIN && errno != EINTR) unplugged();
}

// ---- What others know

// Written before it goes out of its bypass, and only taken away when it is surely back.
bool Wr12::mark(bool out) {
    if (out && !out_) {
        std::ofstream file(places_.mark, std::ios::trunc);
        file << id_ << std::flush;
        if (!file) {
            log_error("The WR12 stays in its bypass, because " + places_.mark + " can't be written");
            return false;
        }
    }
    std::error_code e;
    if (!out) std::filesystem::remove(places_.mark, e);
    out_ = out;
    return true;
}

void Wr12::tell() {
    status_.ready = ready_;
    status_.silent = !ready_ && troubles_ > 1;
    status_.out = status_.one && !in_ && (step_ > 0 || out_);
    status_.receiving = receiving_;
    status_.hz = hz_;
    status_.refused = wanted_hz_ && refused_hz_ == *wanted_hz_;
    status_.lost = lost_;
    status_.safe = !out_ && !status_.asks && (!status_.one || in_) && (began_ || !status_.there);
    if (status_ == told_ || telling_) return;
    // A moment later, because who hears it asks for the next thing.
    telling_ = loop_.after(Millis(0), [this] {
        telling_ = 0;
        told_ = status_;
        changed_();
    });
}

void Wr12::put_back(const Places& places) {
    const std::string id = line_of(places.mark);
    std::error_code e;
    if (!std::filesystem::exists(places.mark, e)) return;
    for (const Device& d : devices(places.tty)) {
        if (d.id != id) continue;
        const int fd = open_port(places.dev + "/" + d.port);
        if (fd < 0) continue;
        say_bypass_now(fd, 1);
        ::close(fd);
    }
}
}  // namespace ox::radio
