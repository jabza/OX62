#include "sstv_mode.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include "common/log.hpp"
#include "common/paths.hpp"
#include "sstv/sstv_next.hpp"
#include "sstv_sender.hpp"

namespace ox::digital {
namespace {
// Of the picture as it will be sent, for whoever shows it. It's in /run/ox62.
constexpr const char* first_look = "picture-to-send.png";

// Where people call, as in OpenX6X00's src/app_sstv.c.
std::vector<Place> places(const std::string&, int region) {
    const bool americas = region == 2;
    return {{"80m", americas ? 3'845'000 : 3'735'000},
            {"40m", americas ? 7'171'000 : 7'165'000},
            {"20m", 14'230'000},
            {"17m", 18'160'000},
            {"15m", 21'340'000},
            {"12m", 24'975'000},
            {"10m", 28'680'000},
            {"6m", 50'510'000}};
}

bool only_of(const std::string& s, const char* letters) {
    return s.find_first_not_of(letters) == std::string::npos;
}

// What the person typed, as it's drawn.
std::string callsign(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    if (s.size() > 15 || !only_of(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/"))
        throw Refused("That isn't a callsign.");
    return s;
}

std::string report_in(const json& args) {
    const std::string s = args.value("report", std::string());
    if (s.empty()) return "595";
    if (s.size() != 3 || !only_of(s, "123456789")) throw Refused("A report has three digits, like 595.");
    return s;
}

double length_s(const std::string& kind) {
    constexpr double leader_and_kind_ms = 910;
    for (int i = 0; i < sstv_mode_count(); ++i) {
        const sstv_mode& m = *sstv_mode_at(i);
        if (kind == m.name)
            return std::round((leader_and_kind_ms + m.pre_sync_ms + sstv_nlines(&m) * sstv_line_ms(&m)) /
                              1000);
    }
    return 0;
}

// From /run/ox62, where the web page puts what somebody added. Only a plain name, so it's never a path to
// somewhere else.
std::string uploaded(const std::string& file) {
    if (file.empty() || file.front() == '.' || file.find('/') != std::string::npos)
        throw Refused("That isn't the name of a file.");
    return paths::run(file);
}
}  // namespace

SstvMode::SstvMode(Digital& digital, Store& store)
    : digital_(digital), store_(store), drawing_(digital.loop()) {
    Service& service = digital.service();
    service.look("pictures", [this](const json&, const Caller&) { return pictures(); });
    service.look("picture_now", [this](const json&, const Caller&) { return now(); });
    service.look("picture_to_send", [this](const json&, const Caller&) { return to_send_; });

    digital.on_listen("start_now", [this](const json&, const Caller&) -> json {
        if (!reader_) throw Refused("Open SSTV first.");
        if (!now_.file.empty()) throw Refused("A picture is already coming in.");
        reader_->start_now();
        return nullptr;
    });

    service.change("picture_add", [this](const json& a, const Caller&) -> json {
        store_.add(uploaded(a.at("file").get<std::string>()), digital_.clock().now(),
                   [this](const std::string& why) {
                       if (!why.empty()) digital_.tell(why, "warn");
                   });
        return nullptr;
    });
    service.change("picture_change", [this](const json& a, const Caller&) -> json {
        store_.change(a.at("file").get<std::string>(), a.at("name").get<std::string>(),
                      a.at("note").get<std::string>());
        return nullptr;
    });
    service.change("picture_delete", [this](const json& a, const Caller&) -> json {
        store_.remove(a.at("file").get<std::string>());
        return nullptr;
    });
    service.change("picture_try", [this](const json& a, const Caller&) -> json {
        draw_first(a);
        return nullptr;
    });
    service.send("picture", [this](const json& a, const Caller& c) -> json {
        send(a, c);
        return nullptr;
    });
}

Mode SstvMode::mode() {
    // Whom the person talks to is told to the reader, as in every mode. Here it's for what is sent.
    struct Told : SstvReader {
        Told(SstvMode& to, const Start& start)
            : SstvReader(
                  start, to.store_,
                  [&to] {
                      const Open* open = to.digital_.open_now();
                      return open ? open->hz : 0;
                  },
                  [&to](const std::string& words) { to.digital_.tell(words); }),
              to_(to) {}
        void talking_to(const std::string& call) override { to_.talking_to_ = call; }
        SstvMode& to_;
    };
    Mode m;
    m.name = "sstv";
    m.label = "SSTV";
    m.mark_hz = 0;
    m.lsb_below_hz = 10'000'000;
    m.places = places;
    m.reader = [this](const Start& start) -> std::unique_ptr<Reader> {
        nothing_comes();
        auto reader = std::make_unique<Told>(*this, start);
        reader_ = reader.get();
        return reader;
    };
    m.sender = [](const Start& start) { return std::make_unique<SstvSender>(start.loop); };
    return m;
}

void SstvMode::closed() {
    reader_ = nullptr;
    talking_to_.clear();
    nothing_comes();
}

// ---- What comes in

void SstvMode::read(const Picture& picture) {
    if (!reader_) return;
    const bool another = picture.ended != now_.file.empty();
    now_ = picture;
    if (picture.ended) {
        if (std::find(sent_kinds.begin(), sent_kinds.end(), picture.kind) != sent_kinds.end())
            digital_.kept().set("pictures.kind", picture.kind);
        now_ = {};
    }
    if (another) digital_.service().changed("pictures");
    digital_.service().changed("picture_now", now());
}

void SstvMode::nothing_comes() {
    if (now_.file.empty()) return;
    now_ = {};
    digital_.service().changed("pictures");
    digital_.service().changed("picture_now", now());
}

json SstvMode::now() const {
    if (now_.file.empty()) return nullptr;
    return {{"file", now_.file},
            {"kind", now_.kind},
            {"percent", now_.percent},
            {"left_s", std::round(now_.left_s)}};
}

json SstvMode::pictures() const {
    json list = json::array();
    for (const Saved& s : store_.pictures())
        list.push_back({{"file", s.file},
                        {"time", s.time},
                        {"hz", s.hz ? json(s.hz) : json()},
                        {"kind", s.about.kind},
                        {"complete", s.about.complete},
                        {"yours", s.about.yours},
                        {"name", s.name},
                        {"note", s.note},
                        {"bytes", s.bytes}});
    return {{"pictures", list}, {"now", now()}};
}

// ---- What goes out

std::string SstvMode::usual_kind() const {
    return digital_.kept().get("pictures.kind", std::string(sent_kinds.front()));
}

SstvMode::Wish SstvMode::wish(const json& args) const {
    Wish w;
    const std::string file = args.value("file", ""), words = args.value("words", "cq"),
                      me = digital_.me().call;
    if (!file.empty()) w.path = store_.path(file);
    w.kind = args.value("kind", usual_kind());
    if (std::find(sent_kinds.begin(), sent_kinds.end(), w.kind) == sent_kinds.end())
        throw Refused("Martin 1, Scottie 1 and Robot 36 can be sent.");
    if (words == "cq" || words == "call") {
        w.top = words == "cq" ? "CQ CQ SSTV" : "";
        w.bottom = me;
    } else if (words == "reply" || words == "73") {
        const std::string to = callsign(args.value("to", talking_to_));
        if (to.empty()) throw Refused("Add their callsign first.");
        w.top = to + " DE " + me;
        w.bottom = words == "73" ? "73" : "UR " + report_in(args);
    } else {
        throw Refused("There are no words with that name.");
    }
    return w;
}

// As it will be sent, in a file.
void SstvMode::draw_first(const json& args) {
    const Wish w = wish(args);
    drawing_.work([this, w, turn = ++asked_] {
        const auto picture = picture_to_send({w.kind + "\n" + w.top + "\n" + w.bottom, w.path});
        bool there = false;
        try {
            if (picture)
                write_whole(paths::run(first_look), png_of(*picture, {}, Squeeze::quickly)), there = true;
        } catch (const std::exception& error) {
            log_warning(std::string("Picture to send: ") + error.what());
        }
        drawing_.tell([this, w, turn, there] {
            if (turn != asked_) return;
            to_send_ = nullptr;
            if (there)
                to_send_ = {{"file", first_look},
                            {"kind", w.kind},
                            {"top", w.top},
                            {"bottom", w.bottom},
                            {"s", length_s(w.kind)}};
            else
                digital_.tell("That picture can't be read.", "warn");
            digital_.service().changed("picture_to_send", to_send_);
        });
    });
}

void SstvMode::send(const json& args, const Caller& caller) {
    digital_.asked_by(args, caller);
    const bool under_way = digital_.sending();
    try {
        if (!reader_) throw Refused("Open SSTV first.");
        const Wish w = wish(args);
        digital_.send({w.kind + "\n" + w.top + "\n" + w.bottom, w.path});
    } catch (...) {
        if (!under_way) digital_.silence();
        throw;
    }
}
}  // namespace ox::digital
