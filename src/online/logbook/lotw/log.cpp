#include "log.hpp"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <stdexcept>

namespace ox::online::logbook {
namespace {
#include "words.inc"

std::string capitals(std::string text) {
    for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return text;
}
std::string field(const std::string& name, const std::string& value, const char* type = "") {
    return "<" + name + ":" + std::to_string(value.size()) + type + ">" + value;
}
std::string line(const std::string& name, const std::string& value) {
    return value.empty() ? "" : field(name, value) + "\n";
}

std::optional<std::string> lotw_mode(const std::string& mode, const std::string& submode) {
    for (const std::string& want : {mode + "%" + submode, submode, mode})
        for (const auto& m : lotw_modes)
            if (!want.empty() && want == m.adif) return m.lotw;
    return {};
}
std::string band_of(const std::string& mhz) {
    const double f = std::atof(mhz.c_str());
    for (const auto& b : lotw_bands)
        if (f >= b.low && f <= b.high) return b.name;
    return "";
}
bool is_band(const std::string& name) {
    return std::any_of(std::begin(lotw_bands), std::end(lotw_bands),
                       [&](const auto& b) { return name == b.name; });
}
template <class List>
bool has(const List& list, const std::string& what) {
    return std::find(std::begin(list), std::end(list), what) != std::end(list);
}

// What TrustedQSL takes for a callsign. Nobody has one that begins with 0 or Q, or with 1 but for these
// three.
bool lotw_takes(const std::string& call) {
    const std::string letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ", digits = "0123456789";
    return call.size() >= 3 && call.size() <= 20 &&
           call.find_first_not_of(letters + digits + "/") == std::string::npos &&
           call.find_first_of(letters) != std::string::npos &&
           call.find_first_of(digits) != std::string::npos && call.front() != '0' && call.front() != 'Q' &&
           call.front() != '/' && call.back() != '/' && call.find("//") == std::string::npos &&
           (call.front() != '1' || call[1] == 'A' || call[1] == 'M' || call[1] == 'S');
}

// The band and the frequency as LoTW wants them. false when it doesn't know the band.
bool tidy_band(std::string& band, std::string& mhz, bool has_to_be_there) {
    if (std::atof(mhz.c_str()) == 0) mhz.clear();
    if (band.empty()) band = band_of(mhz);
    if (band.empty()) return !has_to_be_there;
    if (!is_band(band)) return false;
    if (band != "SUBMM" && band != band_of(mhz)) mhz.clear();
    return true;
}
}  // namespace

std::string lotw_top(const Certificate& certificate, const Station& s, const std::string& program) {
    return field("TQSL_IDENT", program) + "\n<Rec_Type:5>tCERT\n<CERT_UID:1>1\n" +
           field("CERTIFICATE", certificate.base64()) + "<eor>\n" +
           "<Rec_Type:8>tSTATION\n<STATION_UID:1>1\n<CERT_UID:1>1\n" + line("CALL", certificate.call()) +
           line("DXCC", certificate.dxcc()) + line("GRIDSQUARE", s.grid) + line("ITUZ", s.itu) +
           line("CQZ", s.cq) + line("US_STATE", s.state) + line("US_COUNTY", s.county) + "<eor>\n";
}

Signed lotw_contact(const Certificate& certificate, const Station& station, const Contact& contact) {
    Fields c;
    for (const auto& [name, value] : contact.fields) c[name] = capitals(value);
    if (!lotw_takes(c["call"])) return {"", "LoTW doesn't take a callsign like this."};
    const auto mode = lotw_mode(c["mode"], c["submode"]);
    if (!mode) return {"", "LoTW doesn't know this mode."};
    if (!tidy_band(c["band"], c["freq"], true) || !tidy_band(c["band_rx"], c["freq_rx"], false))
        return {"", "LoTW doesn't know this band."};
    std::string &day = c["qso_date"], &time = c["time_on"], &way = c["prop_mode"], &satellite = c["sat_name"];
    if (day.size() != 8 || (time.size() != 4 && time.size() != 6)) return {"", "It has no day or time."};
    if (satellite == "AO-07") satellite = "AO-7";
    const bool known =
        (way.empty() || has(lotw_ways, way)) && (satellite.empty() || has(lotw_satellites, satellite));
    if (!known || (way == "SAT") == satellite.empty()) return {"", "LoTW doesn't know this satellite."};

    if (time.size() == 4) time += "00";
    c["mode"] = *mode;
    day = day.substr(0, 4) + "-" + day.substr(4, 2) + "-" + day.substr(6);
    c["qso_time"] = time.substr(0, 2) + ":" + time.substr(2, 2) + ":" + time.substr(4) + "Z";

    std::string out = "<Rec_Type:8>tCONTACT\n<STATION_UID:1>1\n";
    for (const char* name : {"call", "band", "mode", "freq", "freq_rx", "prop_mode", "sat_name", "band_rx",
                             "qso_date", "qso_time"})
        out += line(capitals(name), c[name]);
    // The order that LoTW puts them in to check the signature.
    std::string text = station.cq + station.grid + station.itu + station.county + station.state;
    for (const char* name : {"band", "band_rx", "call", "freq", "freq_rx", "mode", "prop_mode", "qso_date",
                             "qso_time", "sat_name"})
        text += c[name];
    text = capitals(text);
    return {
        out + field("SIGN_LOTW_V2.0", certificate.sign(text), ":6") + field("SIGNDATA", text) + "\n<eor>\n",
        ""};
}

std::string tq8(const std::string& text) {
    z_stream z{};
    constexpr int as_gzip = 15 + 16;
    if (deflateInit2(&z, Z_DEFAULT_COMPRESSION, Z_DEFLATED, as_gzip, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        throw std::runtime_error("packing for LoTW failed");
    std::string out(deflateBound(&z, text.size()), 0);
    z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(text.data()));
    z.avail_in = static_cast<uInt>(text.size());
    z.next_out = reinterpret_cast<Bytef*>(out.data());
    z.avail_out = static_cast<uInt>(out.size());
    const int result = deflate(&z, Z_FINISH);
    out.resize(z.total_out);
    deflateEnd(&z);
    if (result != Z_STREAM_END) throw std::runtime_error("packing for LoTW failed");
    return out;
}
}  // namespace ox::online::logbook
