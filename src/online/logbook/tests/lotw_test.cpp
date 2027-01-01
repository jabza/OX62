// What is signed for LoTW, compared with what TrustedQSL's own library made of the same log
// (lotw/reference.cpp), and the certificate files that a person may bring.
#include "../lotw/certificate.hpp"
#include "../lotw/log.hpp"
#include "common/base64.hpp"
#include "online/tests/hurt.hpp"
#include "pretend.hpp"

using namespace ox;
using namespace ox::online;
using namespace ox::online::logbook;

namespace {
std::string refused(const std::string& p12, const std::string& password) {
    try {
        Certificate::from_p12(p12, password);
        return "";
    } catch (const Refused& e) {
        return e.what();
    }
}

void certificates() {
    const Certificate c = Certificate::from_p12(file("n0call.p12"), "made up");
    CHECK_EQ(c.call(), "N0CALL");
    CHECK_EQ(c.dxcc(), "291");
    CHECK_EQ(c.from(), "20000101");
    CHECK_EQ(c.until(), "20351231");
    CHECK_EQ(c.ends(), 2057985800.0);  // March 2035
    // What TrustedQSL saved for years, in a way that OpenSSL doesn't open any more by itself.
    CHECK_EQ(Certificate::from_p12(file("old.p12"), "").kept(), c.kept());
    // As Settings keeps it.
    const auto kept = Certificate::from_kept(c.kept());
    CHECK(kept && kept->kept() == c.kept() && kept->call() == "N0CALL");

    for (const char* wrong : {"", "made", "Made up", "\xff"})
        CHECK_EQ(refused(file("n0call.p12"), wrong), "That isn't the password of this file.");
    for (const std::string& odd :
         {std::string(), std::string("x"), std::string(70'000, '0'), file("log.adi")})
        CHECK_EQ(refused(odd, ""), "That isn't a certificate file. It ends in .p12.");
}

void hurt_certificates() {
    // Hurt bytes can only ever give a sentence, or the right thing.
    int n = 0;
    hurt(file("n0call.p12"), [&](const std::string& p12) {
        if (p12.size() > 100'000 || n++ % 4) return;  // each takes the time of a password
        try {
            CHECK_EQ(Certificate::from_p12(p12, "made up").call(), "N0CALL");
        } catch (const Refused&) {
        }
    });
    const std::string kept = Certificate::from_p12(file("old.p12"), "").kept(), pem = *from_base64(kept);
    CHECK(kept.find('\n') == std::string::npos);  // Settings takes one line only
    hurt(pem, [](const std::string& text) {
        if (const auto c = Certificate::from_kept(base64(text))) CHECK_EQ(c->dxcc(), "291");
    });
    hurt(kept, [](const std::string& text) { Certificate::from_kept(text); });
    // Without its key, and a key without its certificate.
    const size_t key = pem.find("-----BEGIN PRIVATE KEY");
    CHECK(key != std::string::npos && !Certificate::from_kept(base64(pem.substr(0, key))));
    CHECK(!Certificate::from_kept(base64(pem.substr(key))));
}

Contact contact(const Fields& fields) {
    Contact c;
    c.fields = fields;
    return c;
}

void like_trusted_qsl() {
    const Certificate mine = Certificate::from_p12(file("n0call.p12"), "made up");
    const auto log = contacts_in(file("log.adi"));
    CHECK_EQ(log.size(), 23u);
    for (const auto& [reference, station] :
         {std::pair{"signed.txt", Station{.grid = "IO91WM"}},
          {"signed-zones.txt", Station{.grid = "IO91WM", .cq = "5", .itu = "8"}}}) {
        std::string all = lotw_top(mine, station, "OX62/test"), no;
        for (const Fields& c : log) {
            const Signed s = lotw_contact(mine, station, contact(c));
            CHECK(s.text.empty() != s.why_not.empty());
            all += s.text;
            if (!s.why_not.empty()) no += s.why_not + "\n";
        }
        CHECK(all.starts_with("<TQSL_IDENT:9>OX62/test\n"));
        all.erase(0, all.find('\n') + 1);
        const std::string want = file(reference);
        CHECK(want.size() > 8000);
        size_t same = 0;
        while (same < all.size() && same < want.size() && all[same] == want[same]) ++same;
        if (!CHECK(all == want))
            std::printf("%s from byte %zu on:\n%s\nand not\n%s\n", reference, same,
                        want.substr(same, 200).c_str(), all.substr(same, 200).c_str());
        // The same four that it turns down.
        CHECK_EQ(no,
                 "LoTW doesn't take a callsign like this.\nLoTW doesn't know this mode.\n"
                 "LoTW doesn't know this band.\nLoTW doesn't know this satellite.\n");
        CHECK(all.find("secret") == std::string::npos);
        CHECK_EQ(unpacked(tq8(all)), all);
    }
}

void odd_contacts() {
    const Certificate mine = Certificate::from_p12(file("old.p12"), "");
    const Fields right = contacts_in(file("log.adi"))[0];
    const auto why = [&](const char* field, const std::string& value) {
        Fields f = right;
        f[field] = value;
        return lotw_contact(mine, {}, contact(f)).why_not;
    };
    CHECK_EQ(why("call", "K1ABC"), "");
    for (const char* call :
         {"", "K1", "/K1ABC", "K1ABC/", "K1//ABC", "QABC1", "0ABC", "12345", "ABCDE", "K1AB\nC", "K1ABC>"})
        CHECK_EQ(why("call", call), "LoTW doesn't take a callsign like this.");
    for (const char* day : {"", "2026-12-31", "2026123"})
        CHECK_EQ(why("qso_date", day), "It has no day or time.");
    for (const char* time : {"", "20", "20:15:00"}) CHECK_EQ(why("time_on", time), "It has no day or time.");
    CHECK_EQ(why("band", "1000m"), "LoTW doesn't know this band.");
    CHECK_EQ(why("sat_name", "RS-44"), "LoTW doesn't know this satellite.");
}
}  // namespace

int main() {
    certificates();
    hurt_certificates();
    like_trusted_qsl();
    odd_contacts();
    return checks_failed();
}
