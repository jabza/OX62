#include "codec.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <utility>
#include <vector>

#include "common/log.hpp"
#include "common/paths.hpp"

namespace ox::digital {
namespace {
using namespace std::chrono_literals;

constexpr auto rest = 1s;                 // before it's started again
constexpr size_t longest_line = 200'000;  // it sends sound in lines of 44,000 letters
constexpr uint8_t sound_frame = 1, control_frame = 2;

std::string program() {
    const char* folder = std::getenv("OX62_DECODERS");  // the tests have it somewhere else
    return std::string(folder ? folder : "/usr/bin") + "/wsjt-codec";
}
}  // namespace

Codec::Codec(Loop& loop, const std::string& folder, std::function<void()> begun,
             std::function<void(const json&)> line)
    : loop_(loop), folder_(paths::run(folder)), begun_(std::move(begun)), line_(std::move(line)) {
    starting_ = loop_.after(0ms, [this] { start(); });
}

Codec::~Codec() {
    loop_.cancel(starting_);
}

void Codec::start() {
    starting_ = 0;
    saying_.clear();
    try {
        std::filesystem::create_directories(folder_);
        // Without -w 0 it first measures for seconds how to do its sums fastest. Its threads need more room
        // than usual on their stacks.
        child_ = std::make_unique<Child>(
            loop_, std::vector<std::string>{program(), "-w", "0", "-a", folder_, "-t", folder_},
            std::vector<std::string>{"OMP_STACKSIZE=10M"}, [this](std::span<const char> s) { said(s); },
            [this](const std::string& how) { ended(how); });
    } catch (const std::exception& e) {
        return ended(e.what());
    }
    // Sound in whole numbers of 16 bits, one channel, 12,000 samples a second.
    const char header[8] = {'W', 'S', 'J', 'T', 0, 1, 12, 0};
    child_->write(header);
    begun_();
}

void Codec::ended(const std::string& how) {
    child_.reset();
    // Every second the same would fill the log.
    if (std::exchange(trouble_, how) != how) log_warning("wsjt-codec: " + how + ". It's started again.");
    if (!starting_) starting_ = loop_.after(rest, [this] { start(); });
}

void Codec::again(const std::string& why) {
    if (child_) ended(why);
}

void Codec::write(uint8_t type, std::span<const char> body) {
    static_assert(std::endian::native == std::endian::little);
    char head[5];
    const auto size = static_cast<uint32_t>(body.size());
    head[0] = static_cast<char>(type);
    std::memcpy(head + 1, &size, sizeof size);
    child_->write(head);
    child_->write(body);
}

void Codec::tell(const json& what) {
    // What a person typed may have half a letter in it.
    if (child_) write(control_frame, what.dump(-1, ' ', false, json::error_handler_t::replace));
}

void Codec::sound(std::span<const float> samples) {
    if (!child_) return;
    std::vector<int16_t> whole(samples.size());
    std::transform(samples.begin(), samples.end(), whole.begin(), [](float s) {
        return static_cast<int16_t>(std::lround(std::clamp(s, -1.0f, 1.0f) * 32767));
    });
    write(sound_frame, {reinterpret_cast<const char*>(whole.data()), whole.size() * sizeof(int16_t)});
}

void Codec::said(std::span<const char> piece) {
    trouble_.clear();
    while (!piece.empty()) {
        const auto end = std::find(piece.begin(), piece.end(), '\n');
        saying_.append(piece.begin(), end);
        if (saying_.size() > longest_line) saying_.assign("?");
        if (end == piece.end()) return;
        piece = piece.subspan(static_cast<size_t>(end - piece.begin()) + 1);
        const json line = json::parse(std::exchange(saying_, {}), nullptr, false);
        if (!line.is_object()) continue;
        try {
            line_(line);
        } catch (const json::exception& e) {  // something is of another kind than it should be
            log_warning(std::string("wsjt-codec: ") + e.what());
        }
    }
}
}  // namespace ox::digital
