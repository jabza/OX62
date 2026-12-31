// The folder of pictures: what is in it after a restart, who may name and delete what, and what the web page
// puts there.
#include "digital/pictures/store.hpp"

#include <unistd.h>

#include <filesystem>
#include <fstream>

#include "check.hpp"
#include "common/bus.hpp"
#include "until.hpp"

using namespace ox::digital;
namespace fs = std::filesystem;
using ox::Loop, ox::wait_for;

namespace {
constexpr double noon = 1'798'718'400;  // 31 December 2026, 12:00 UTC

struct Folder {
    std::string path = fs::temp_directory_path() / ("pictures-" + std::to_string(getpid()));
    Folder() { fs::create_directories(path); }
    ~Folder() { fs::remove_all(path); }
};

struct Bench {
    explicit Bench(const std::string& folder) : store(loop, folder, [this] { ++changes; }) {
        CHECK(wait_for(loop, 5000, [&] { return changes > 0; }));
    }
    std::string save(double time, int64_t hz, About about = {"Martin 1", true, false}, bool chart = false) {
        const std::string file = store.begin(time, hz, chart);
        std::string why = "not yet";
        store.put(file, Raster(16, 8), about, true, [&](const std::string& w) { why = w; });
        CHECK(wait_for(loop, 5000, [&] { return why != "not yet"; }));
        CHECK_EQ(why, "");
        return file;
    }
    Loop loop;
    int changes = 0;
    Store store;
};

template <class Fn>
std::string refused(Fn fn) {
    try {
        fn();
    } catch (const ox::Refused& no) {
        return no.what();
    }
    return "";
}

void kept_through_a_restart(const std::string& folder) {
    std::string file, chart;
    {
        Bench b(folder);
        CHECK(b.store.pictures().empty());
        file = b.save(noon, 14'230'000);
        CHECK_EQ(file, "20261231-120000-14230000.png");
        CHECK_EQ(b.save(noon, 14'230'000, {"Robot 36", false, false}), "20261231-120001-14230000.png");
        chart = b.save(noon - 9, 4'610'000, {"Weather chart", true, false}, true);
        CHECK_EQ(chart, "chart-20261231-115951-4610000.png");
        b.store.change(file, "The lake", "From \"home\"\n\xc3\xa4");
        CHECK_EQ(refused([&] { b.store.change(file, std::string(32, 'x'), ""); }),
                 "The name is too long. 31 letters fit.");
        CHECK_EQ(refused([&] { b.store.change(file, "", std::string(64, 'x')); }),
                 "The note is too long. 63 letters fit.");
    }
    std::ofstream(folder + "/20261231-120000-1.png") << "not a picture";
    std::ofstream(folder + "/holiday.png") << "somebody else's";
    std::ofstream(folder + "/20261231-120001-14230000.png.new") << "half of one";
    fs::create_directory(folder + "/20261231-130000-1.png");
    Bench b(folder);
    const auto all = b.store.pictures();
    if (!CHECK_EQ(all.size(), 2u)) return;
    CHECK_EQ(all[0].file, "20261231-120001-14230000.png");
    CHECK(!all[0].about.complete && all[0].about.kind == "Robot 36");
    CHECK_EQ(all[1].name, "The lake");
    CHECK_EQ(all[1].note, "From \"home\"\n\xc3\xa4");
    CHECK(all[1].about.complete && !all[1].about.yours && all[1].hz == 14'230'000 && all[1].time == noon);
    CHECK_EQ(all[1].bytes, static_cast<int64_t>(fs::file_size(folder + "/" + file)));
    CHECK(!fs::exists(folder + "/20261231-120001-14230000.png.new"));
    CHECK(fs::exists(folder + "/holiday.png"));

    // Only what is in the list can be reached.
    for (const char* bad : {"holiday.png", "../store_test", "", "20261231-120000-1.png", "/etc/passwd"}) {
        CHECK_EQ(refused([&] { b.store.remove(bad); }), "That picture is already gone.");
        CHECK_EQ(refused([&] { b.store.path(bad); }), "That picture is already gone.");
        CHECK_EQ(refused([&] { b.store.change(bad, "a", "b"); }), "That picture is already gone.");
    }
    b.store.remove(file);
    b.store.remove(chart);
    CHECK(!fs::exists(folder + "/" + file) && !fs::exists(folder + "/" + chart));
    CHECK_EQ(refused([&] { b.store.remove(file); }), "That picture is already gone.");
    CHECK_EQ(b.store.pictures().size(), 1u);
}

void coming_in(const std::string& folder) {
    Bench b(folder);
    const std::string file = b.store.begin(noon + 60, 1);
    CHECK(b.store.pictures().empty());
    b.store.put(file, Raster(9, 9), {"PD50", false, false}, false);
    CHECK(b.store.busy());
    CHECK(wait_for(b.loop, 5000, [&] { return !b.store.busy(); }));
    CHECK_EQ(b.store.pictures().size(), 1u);
    CHECK_EQ(refused([&] { b.store.remove(file); }), "Wait until the whole picture is here.");
    CHECK_EQ(refused([&] { b.store.change(file, "a", ""); }), "Wait until the whole picture is here.");
    // It wasn't one, though the next step is still being written.
    b.store.put(file, Raster(9, 9), {"PD50", false, false}, false);
    b.store.drop(file);
    CHECK(b.store.pictures().empty());
    CHECK(wait_for(b.loop, 5000, [&] { return !b.store.busy(); }));
    wait_for(b.loop, 50);
    CHECK(b.store.pictures().empty());
    CHECK(!fs::exists(folder + "/" + file));
    // The mode was closed: it stays as far as it had come, and can be deleted.
    const std::string left = b.store.begin(noon + 60, 1);
    b.store.put(left, Raster(9, 9), {"PD50", false, false}, false);
    b.store.leave(left);
    CHECK(wait_for(b.loop, 5000, [&] { return !b.store.busy(); }));
    CHECK_EQ(b.store.pictures().size(), 1u);
    b.store.remove(left);
    b.store.leave("");
}

void no_more_than_fit(const std::string& folder) {
    Bench b(folder);
    const std::string own = b.save(noon - 1000, 1, {"Your own", true, true});
    const std::string old_chart = b.save(noon - 1000, 1, {"Weather chart", true, false}, true);
    const std::string first = b.save(noon, 1);
    for (int i = 1; i < 505; ++i) b.save(noon + i, 1);
    CHECK_EQ(b.store.pictures().size(), 500u);
    CHECK(!fs::exists(folder + "/" + first));
    CHECK(fs::exists(folder + "/" + own));
    CHECK(fs::exists(folder + "/" + old_chart));
    for (int i = 1; i <= 200; ++i) b.save(noon + i, 1, {"Weather chart", true, false}, true);
    CHECK(!fs::exists(folder + "/" + old_chart));
    CHECK_EQ(b.store.pictures().size(), 500u);
}

void from_the_web_page(const std::string& folder) {
    Bench b(folder);
    const std::string upload = folder + "/upload";
    const auto put = [&](const std::string& bytes) { std::ofstream(upload, std::ios::binary) << bytes; };
    std::string why = "not yet";
    const auto done = [&](const std::string& w) { why = w; };
    const auto add = [&] {
        why = "not yet";
        b.store.add(upload, noon, done);
        CHECK(wait_for(b.loop, 5000, [&] { return why != "not yet"; }));
        return why;
    };
    CHECK_EQ(refused([&] { b.store.add(upload, noon, done); }), "That isn't a picture. JPEG and PNG work.");
    put("GIF89a");
    CHECK_EQ(refused([&] { b.store.add(upload, noon, done); }), "That isn't a picture. JPEG and PNG work.");
    put("\x89PNG" + std::string(11 << 20, 'x'));
    CHECK_EQ(refused([&] { b.store.add(upload, noon, done); }), "That picture is too big. 10 MB fit.");
    fs::remove(upload);
    fs::create_symlink("/etc/passwd", upload);
    CHECK_EQ(refused([&] { b.store.add(upload, noon, done); }), "That isn't a picture. JPEG and PNG work.");
    fs::remove(upload);

    put(png_of(Raster(2000, 500)).substr(0, 300));
    CHECK_EQ(add(), "That picture is damaged.");
    CHECK(b.store.pictures().empty());
    put(png_of(Raster(2000, 500)));
    CHECK_EQ(add(), "");
    CHECK(!fs::exists(upload));
    const auto all = b.store.pictures();
    if (!CHECK_EQ(all.size(), 1u)) return;
    CHECK(all[0].about.yours && all[0].about.kind == "Your own");
    std::ifstream in(b.store.path(all[0].file), std::ios::binary);
    const auto back = picture_in(std::string(std::istreambuf_iterator<char>(in), {}));
    CHECK(back && back->w == 1280 && back->h == 320);
}
}  // namespace

int main() {
    for (const auto test : {kept_through_a_restart, coming_in, no_more_than_fit, from_the_web_page}) {
        Folder folder;
        test(folder.path);
    }
    return checks_failed();
}
