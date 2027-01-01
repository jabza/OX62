// The frequencies of PSK and Olivia are from OpenX6X00 (LGPL-2.1-or-later): src/digi_freqs.c.
#include "text_modes.hpp"

#include "olivia_decoder.hpp"
#include "olivia_signals.hpp"
#include "psk_decoder.hpp"
#include "rtty_decoder.hpp"
#include "shapes.hpp"

namespace ox::digital::text {
namespace {
// ---- RTTY

std::vector<Place> rtty_places(const std::string& kind, int region) {
    // The German weather service, each under the name of the ham band that it's nearest to: the lower ones
    // are heard at night, the upper ones by day. The signal is at 1,500 Hz.
    if (kind == "weather")
        return {{"80m", 4'581'500},
                {"40m", 7'644'500},
                {"30m", 10'099'300},
                {"", 11'037'500},
                {"20m", 14'465'800}};
    return {{"160m", 1'838'000}, {"80m", 3'585'000},  {"40m", region == 2 ? 7'085'000 : 7'045'000},
            {"30m", 10'143'000}, {"20m", 14'083'000}, {"17m", 18'098'000},
            {"15m", 21'083'000}, {"12m", 24'923'000}, {"10m", 28'083'000}};
}

TextKind rtty_reads(const std::string& kind) {
    const RttyKind& k = *rtty_kind(kind);
    TextKind t;
    t.decoder = [&k](float hz, Decoder::Found found) {
        return std::make_unique<RttyDecoder>(k, hz, std::move(found));
    };
    t.signals = [&k] { return std::make_unique<Shapes>(Shapes::rtty(k.baud, k.shift_hz)); };
    t.squelch = Squelch::rtty;
    t.fair = .69f;
    t.clear = .77f;
    t.reach_hz = 100;
    t.near_hz = 20;
    t.off_hz = 8;
    t.mistaken_hz = 0;
    t.quiet_s = 2;
    t.kept_s = 4;
    return t;
}

Typed rtty_sends(const std::string& kind, const std::string& text) {
    const RttyKind& k = *rtty_kind(kind);
    return k.weather ? Typed{} : rtty_sound(k, text);
}

// ---- PSK

std::vector<Place> psk_places(const std::string&, int region) {
    return {{"160m", 1'838'000},
            {"80m", 3'580'000},
            {"40m", region == 1   ? 7'040'000
                    : region == 2 ? 7'070'000
                                  : 7'035'000},
            {"30m", 10'140'000},
            {"20m", 14'070'000},
            {"17m", 18'097'000},
            {"15m", 21'070'000},
            {"12m", 24'920'000},
            {"10m", 28'120'000},
            {"6m", 50'290'000}};
}

TextKind psk_reads(float baud) {
    TextKind t;
    t.decoder = [baud](float hz, Decoder::Found found) {
        return std::make_unique<PskDecoder>(baud, hz, std::move(found));
    };
    t.signals = [baud] { return std::make_unique<Shapes>(Shapes::psk(baud)); };
    t.squelch = Squelch::psk;
    t.fair = .7f;
    t.clear = .8f;
    t.reach_hz = 30;
    t.near_hz = 5;
    t.off_hz = 2.5f;
    t.mistaken_hz = baud / 2;
    t.quiet_s = 3;
    t.kept_s = 4;
    return t;
}

TextMode psk(const std::string& name, const std::string& label, float baud) {
    return {name,
            label,
            {{"", .8f * baud}},
            psk_places,
            [baud](const std::string&) { return psk_reads(baud); },
            [baud](const std::string&, const std::string& text) { return psk_sound(baud, text); }};
}

// ---- Olivia

std::vector<Place> olivia_places(const std::string&, int region) {
    return {{"160m", region == 2 ? 1'825'500 : 1'837'500},
            {"80m", 3'581'500},
            {"40m", region == 2 ? 7'038'500 : 7'071'000},
            {"30m", 10'141'500},
            {"20m", 14'071'000},
            {"17m", 18'097'500},
            {"15m", 21'071'000},
            {"12m", 24'921'000},
            {"10m", 28'121'000}};
}

TextKind olivia_reads(const std::string& kind) {
    const OliviaKind& k = *olivia_kind(kind);
    TextKind t;
    t.decoder = [&k](float hz, Decoder::Found found) {
        return std::make_unique<OliviaDecoder>(k, hz, std::move(found));
    };
    t.signals = [&k] { return std::make_unique<OliviaSignals>(k); };
    t.squelch = Squelch::olivia;
    t.fair = .2f;
    t.clear = .5f;
    t.reach_hz = 120;
    t.near_hz = 100;
    t.off_hz = 8;
    t.mistaken_hz = 0;
    t.quiet_s = 5;  // a block takes two of them
    t.kept_s = 12;
    return t;
}

Typed olivia_sends(const std::string& kind, const std::string& text) {
    return olivia_sound(*olivia_kind(kind), text);
}
}  // namespace

// The mark is in the middle of a signal, so the widths are half of what it takes.
const std::vector<TextMode>& text_modes() {
    static const std::vector<TextMode> all = {{"rtty",
                                               "RTTY",
                                               {{"ham", 125}, {"reversed", 125}, {"weather", 275}},
                                               rtty_places,
                                               rtty_reads,
                                               rtty_sends},
                                              psk("psk31", "PSK31", 31.25f),
                                              psk("psk63", "PSK63", 62.5f),
                                              {"olivia",
                                               "Olivia",
                                               {{"8/250", 125}, {"16/500", 250}, {"32/1000", 500}},
                                               olivia_places,
                                               olivia_reads,
                                               olivia_sends}};
    return all;
}
}  // namespace ox::digital::text
