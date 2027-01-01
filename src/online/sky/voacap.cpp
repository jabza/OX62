#include "voacap.hpp"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <thread>

#include "common/log.hpp"

namespace fs = std::filesystem;

namespace ox::online {
namespace {
constexpr size_t columns = 11, first_column = 11, column_wide = 5, label_at = 66;
constexpr float voice_db = 34;  // it counts the noise in 1 Hz, and a voice is 2,500 Hz wide
constexpr auto longest = std::chrono::seconds(60);
constexpr uintmax_t biggest = 20'000'000;

template <class... Args>
std::string print(const char* form, Args... args) {
    char text[120];
    std::snprintf(text, sizeof text, form, args...);
    return text;
}

// "51.52N", as wide as asked.
std::string degrees(double value, int wide, char plus, char minus) {
    return print("%*.2f%c", wide, std::abs(value), value >= 0 ? plus : minus);
}

// Every letter of these has its place, as on a punched card. The last 1.00 is for sporadic E: the usual
// advice is less, but with all of it the forecast was nearest to what was really heard. 145 is a quiet place.
std::string circuit_cards(const Deck& deck, const Circuit& c, bool first) {
    std::string out = "LINEMAX      55       number of lines-per-page\nCOEFFS    CCIR\n";
    out += print("TIME      %5d%5d    1    1\n", deck.first_hour, deck.last_hour);
    out += print("MONTH     %5d%5.2f\n", deck.year, static_cast<double>(deck.month));
    out += print("SUNSPOT   %4.0f.\n", deck.sunspots);
    out += "LABEL     A                   B                   \n";
    out += "CIRCUIT   " + degrees(c.from.lat, 5, 'N', 'S') + degrees(c.from.lon, 9, 'E', 'W') +
           degrees(c.to.lat, 9, 'N', 'S') + degrees(c.to.lon, 9, 'E', 'W') + "  S     0\n";
    out += "SYSTEM       1. 145. 0.10  50. 40.0 3.00 0.10\nFPROB      1.00 1.00 1.00 1.00\n";
    // These two may only stand before the first EXECUTE.
    if (first)
        for (int end = 1; end <= 2; ++end)
            out += print("ANTENNA   %5d%5d    2   30     0.000[default/isotrope     ]  0.0%10.4f\n", end, end,
                         end == 1 ? 1.0 : 0.0);
    out += "FREQUENCY ";
    for (size_t i = 0; i < columns; ++i) out += print("%5.2f", i < c.mhz.size() ? c.mhz[i] : 0.0);
    return out + "\nMETHOD       30    0\nEXECUTE       0\n";
}

std::string label_of(const std::string& line) {
    if (line.size() <= label_at) return "";
    const size_t from = line.find_first_not_of(' ', label_at), to = line.find_last_not_of(" \r");
    return from == std::string::npos || to < from ? "" : line.substr(from, to - from + 1);
}

// The folder it wants to find everything in. What it only reads are links.
bool prepare(const Voacap& v) {
    std::error_code error;
    fs::create_directories(v.work + "/run", error);
    for (const char* name : {"coeffs", "database", "antennas"}) {
        const fs::path link = v.work + "/" + name, to = fs::absolute(v.tables) / name;
        if (fs::read_symlink(link, error) == to) continue;
        fs::remove(link, error);
        fs::create_directory_symlink(to, link, error);
        if (error) return false;
    }
    return true;
}

bool run(const Voacap& v, const std::atomic<bool>& ending) {
    std::string words[] = {v.program, "-s", v.work, "deck.dat", "deck.out"};
    char* arguments[] = {words[0].data(), words[1].data(), words[2].data(),
                         words[3].data(), words[4].data(), nullptr};
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    for (const int fd : {1, 2}) posix_spawn_file_actions_addopen(&files, fd, "/dev/null", O_WRONLY, 0);
    pid_t pid = 0;
    const int error = posix_spawn(&pid, v.program.c_str(), &files, nullptr, arguments, environ);
    posix_spawn_file_actions_destroy(&files);
    if (error) return false;
    const auto end = std::chrono::steady_clock::now() + longest;
    int status = 0;
    while (waitpid(pid, &status, WNOHANG) == 0) {
        if (ending || std::chrono::steady_clock::now() > end) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
}  // namespace

std::string cards(const Deck& deck) {
    std::string out;
    for (const Circuit& c : deck.circuits) out += circuit_cards(deck, c, out.empty());
    return out + "QUIT\n";
}

std::optional<Signals> read_tables(const std::string& text, const Deck& deck) {
    const size_t hours = static_cast<size_t>(deck.last_hour - deck.first_hour + 1);
    Signals all(deck.circuits.size());
    size_t at = 0;  // hours seen so far
    bool inside = false;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        // The whole label counts: "SNR" isn't "SNR UP".
        const std::string label = label_of(line);
        if (label == "FREQ") {
            if (++at > hours * all.size()) return {};
            inside = true;
            all[(at - 1) / hours].emplace_back(deck.circuits[(at - 1) / hours].mhz.size(),
                                               std::numeric_limits<float>::quiet_NaN());
        } else if (label == "SNR" && inside) {
            std::vector<float>& row = all[(at - 1) / hours].back();
            for (size_t i = 0; i < row.size(); ++i) {
                const std::string number = line.substr(first_column + i * column_wide, column_wide);
                char* rest = nullptr;
                const float db = std::strtof(number.c_str(), &rest);
                if (rest != number.c_str() && std::isfinite(db)) row[i] = db - voice_db;
            }
        }
    }
    return at == hours * all.size() ? std::optional(std::move(all)) : std::nullopt;
}

bool Voacap::is_there() const {
    return access(program.c_str(), X_OK) == 0 && access((tables + "/coeffs/coeff01w.bin").c_str(), R_OK) == 0;
}

std::optional<Signals> Voacap::ask(const Deck& deck, const std::atomic<bool>& ending) const {
    if (!prepare(*this)) return {};
    const std::string in = work + "/run/deck.dat", out = work + "/run/deck.out";
    std::error_code error;
    fs::remove(out, error);
    std::ofstream(in) << cards(deck);
    if (!run(*this, ending)) return {};
    if (const uintmax_t size = fs::file_size(out, error); error || size > biggest) return {};
    std::ifstream answer(out);
    return read_tables({std::istreambuf_iterator<char>(answer), {}}, deck);
}
}  // namespace ox::online
