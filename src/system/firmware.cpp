#include "firmware.hpp"

#include <sys/stat.h>
#include <systemd/sd-daemon.h>

#include <filesystem>

#include "clock.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"
#include "files.hpp"
#include "xgf.hpp"

namespace ox::system {
namespace {
constexpr int off_by_itself_s = 4 * 60;
constexpr const char* not_finished =
    "It didn't finish, so the radio can't hear anything yet. Press Write to do it again.";

bool is_x6200() {
    return read_file(place("/proc/device-tree/compatible")).find("xiegu,x6200") != std::string::npos;
}
}  // namespace

const RadioFirmware& right_firmware() {
    static const RadioFirmware right{
        "1.0.8",
        "x6200_mcu_20260820141208.xgf",
        "9a19f97a5ad9e141a3663d222f984073bf0b18b38d4662604372a0036f9daa23",
        524288,
        "https://xiegu.eu/wp-content/uploads/sites/4/2026/10/x6200udimg-260820001.zip",
        371310845,
    };
    return right;
}

Firmware::Firmware(Loop& loop, Kept& kept, Screen& screen, Parts parts, std::function<void()> changed,
                   RadioFirmware right)
    : loop_(loop),
      kept_(kept),
      screen_(screen),
      parts_(std::move(parts)),
      changed_(std::move(changed)),
      right_(std::move(right)) {
    // Unless the chip says something meanwhile.
    loop_.after(Millis(20'000), [this] {
        if (kept_.get("firmware_unfinished", false) && !progress_.job.is_object())
            finish(false, not_finished);
    });
}

Firmware::~Firmware() {
    // Halfway through would leave a chip without firmware, so this waits. systemd ends whatever doesn't stop
    // in time, unless it hears that there is something to wait for.
    while (writer_.joinable() && !written_) {
        sd_notify(0, "EXTEND_TIMEOUT_USEC=5000000");
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    if (writer_.joinable()) writer_.join();
}

std::string Firmware::file() const {
    return paths::data("firmware/" + right_.file);
}

std::string Firmware::good_file() const {
    std::string bytes = read_file(file());
    return bytes.size() == right_.bytes && sha256(bytes) == right_.checksum ? bytes : "";
}

json Firmware::status() const {
    return {{"version", on_chip_},
            {"right", right_.version},
            {"ready", on_chip_ != right_.version && std::filesystem::exists(file())},
            // The last write didn't end well, so the chip has no firmware.
            {"unfinished", kept_.get("firmware_unfinished", false)},
            {"job", progress_.job},
            {"result", progress_.result}};
}

void Firmware::chip_says(const std::string& version) {
    if (version == on_chip_ || writing()) return;
    on_chip_ = version;
    if (!version.empty()) {
        // It has firmware, or it couldn't say so.
        const bool was_ours =
            kept_.get("firmware_unfinished", false) || !kept_.get("firmware_written").is_null();
        kept_.set("firmware_unfinished", nullptr);
        kept_.set("firmware_written", nullptr);
        if (version == right_.version && was_ours)
            screen_.tell("The radio firmware is now " + version + ".", "ok");
        std::error_code e;
        if (version == right_.version) std::filesystem::remove(file(), e);
    }
    changed_();
}

void Firmware::install(bool write_now) {
    if (progress_.job.is_object()) throw Refused("It's busy with that already.");
    // The first is what our own card says, whatever radio it's in. An X6100's chip says 1.1.something.
    if (!is_x6200() || !(on_chip_.empty() || on_chip_.starts_with("1.0.")))
        throw Refused("This firmware is only for the X6200.");
    if (on_chip_ == right_.version) throw Refused(right_.version + " is the right one.");
    if (!parts_.plugged_in()) throw Refused("Plug the radio in first.");
    const std::string firmware = good_file();
    if (firmware.empty()) return download();
    if (!write_now) return finish(true, "Ready to write it. You won't hear anything until it's done.");

    progress_ = {{{"what", "firmware"}, {"step", "prepare"}, {"percent", 0}}, nullptr};
    changed_();
    parts_.make_room([this, firmware](bool ready) {
        if (ready) return write(firmware);
        parts_.back_to_normal();
        finish(false, "Nothing was changed. Try again.");
    });
}

// ---- Getting it

void Firmware::download() {
    progress_ = {{{"what", "firmware"}, {"step", "download"}, {"percent", 0}, {"left_s", nullptr}}, nullptr};
    changed_();
    const auto finder = std::make_shared<XgfFinder>(right_.bytes, right_.checksum);
    const double began = clock_now();
    fetch_ = std::make_unique<Fetch>(
        loop_,
        Request{right_.where, "",
                [finder](const char* data, size_t size) { return finder->take(data, size); }},
        [this, began](double got, double) {
            progress_.job["percent"] = int(100 * std::min(got / right_.where_bytes, 1.0));
            progress_.job["left_s"] =
                int((right_.where_bytes - got) * (clock_now() - began) / std::max(got, 1.0));
            changed_();
        },
        [this, finder](const Fetched& f) {
            fetch_.reset();
            if (!finder->found().empty()) {
                std::error_code e;
                std::filesystem::create_directories(std::filesystem::path(file()).parent_path(), e);
                try {
                    write_file(file(), finder->found(), 0600);
                } catch (const std::exception& problem) {
                    log_error(problem.what());
                    return finish(false, "The card couldn't be written. Nothing was changed.");
                }
                return finish(true, "Ready to write it. You won't hear anything until it's done.");
            }
            const bool moved = f.status == 404 || f.status == 410;
            finish(false, moved  ? "Xiegu's website doesn't have this file any more. Look for an OX62 update."
                          : f.ok ? "Xiegu's file isn't the one we tested, so nothing was changed."
                          : f.status ? "The download stopped. Press to go on."
                                     : "Couldn't reach the internet. Try again later.");
        });
}

void Firmware::stop() {
    if (!fetch_) return;
    fetch_.reset();
    progress_ = {};
    changed_();
}

// ---- Writing it

void Firmware::write(const std::string& firmware) {
    progress_.job["step"] = "write";
    changed_();
    // Said before the first byte, so that it's known whatever happens.
    was_unfinished_ = kept_.get("firmware_unfinished", false);
    kept_.set("firmware_unfinished", true);
    written_ = false;
    writer_ = std::thread([this, firmware] {
        const Written how = write_firmware(
            parts_.devices, firmware,
            [this](int percent) {
                loop_.post([this, percent] {
                    progress_.job["percent"] = percent;
                    progress_.job["left_s"] = (100 - percent) * 30 / 100;
                    changed_();
                });
            },
            parts_.patience);
        written_ = true;
        loop_.post([this, how] { written(how); });
    });
}

void Firmware::written(Written how) {
    writer_.join();
    if (how == Written::not_begun) {
        // Nothing changed now. But was there anything on it before? Without its firmware the chip may not
        // come back from being switched off, and Radio would try to start it again. So neither of them
        // happens.
        if (was_unfinished_)
            return finish(
                false,
                "The radio chip didn't answer. Leave the radio on and plugged in, and press Write again.");
        kept_.set("firmware_unfinished", nullptr);
        parts_.back_to_normal();
        return finish(false, "Nothing was changed. Try again.");
    }
    if (how == Written::halfway) return finish(false, not_finished);
    kept_.set("firmware_unfinished", nullptr);
    kept_.set("firmware_written", right_.version);
    progress_ = {
        {{"what", "firmware"}, {"step", "done"}, {"until", int64_t(clock_now()) + off_by_itself_s}},
        {{"what", "firmware"},
         {"ok", true},
         {"words", "Done. The radio switches off by itself in about 4 minutes. Then switch it on again."}}};
    changed_();
    parts_.all_done();
}

void Firmware::finish(bool ok, const std::string& words) {
    progress_ = {nullptr, {{"what", "firmware"}, {"ok", ok}, {"words", words}}};
    screen_.tell(words, ok ? "ok" : "warn");
    changed_();
}
}  // namespace ox::system
