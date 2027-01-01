// What TrustedQSL's own library makes of log.adi, to compare ours with. It isn't built with OX62.
//   reference old.p12 log.adi GRID [CQ-ZONE ITU-ZONE] > signed.txt
// Build it with the sources of TrustedQSL's library (src/ in https://sourceforge.net/p/trustedqsl/tqsl) and
// give it an empty TQSLDIR with TrustedQSL's config.xml in it. The first line it writes names the program,
// and isn't kept: signed.txt and signed-zones.txt (with the zones 5 and 8) begin after it.
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

#include "tqslconvert.h"
#include "tqslerrno.h"
#include "tqsllib.h"

namespace {
void check(int failed, const char* what) {
    if (!failed) return;
    std::fprintf(stderr, "%s: %s\n", what, tqsl_getErrorString());
    std::exit(1);
}

// It asks for a place page by page, as its window does.
tQSL_Location place(const std::map<std::string, std::string>& is) {
    tQSL_Location all;
    check(tqsl_initStationLocationCapture(&all), "place");
    check(tqsl_setStationLocationCapturePage(all, 1), "place");
    for (int more = 1; more;) {
        int fields = 0;
        check(tqsl_getNumLocationField(all, &fields), "place");
        for (int i = 0; i < fields; ++i) {
            char name[256];
            int kind = 0, choices = 0;
            tqsl_getLocationFieldDataGABBI(all, i, name, sizeof name);
            tqsl_getLocationFieldInputType(all, i, &kind);
            const auto it = is.find(name);
            if (it == is.end()) continue;
            if (kind == TQSL_LOCATION_FIELD_TEXT)
                tqsl_setLocationFieldCharData(all, i, it->second.c_str());
            else
                tqsl_getNumLocationFieldListItems(all, i, &choices);
            for (int k = 0; k < choices; ++k) {
                char choice[256];
                tqsl_getLocationFieldListItem(all, i, k, choice, sizeof choice);
                if (it->second == choice) tqsl_setLocationFieldIndex(all, i, k);
            }
            tqsl_updateStationLocationCapture(all);
        }
        if (tqsl_hasNextStationLocationCapture(all, &more)) more = 0;  // that's how it says so
        if (more) check(tqsl_nextStationLocationCapture(all), "place");
    }
    return all;
}
}  // namespace

int main(int n, char** args) {
    if (n != 4 && n != 6) return 2;
    check(tqsl_init(), "start");
    const auto yes = [](int, const char*, void*) { return 0; };
    check(tqsl_importPKCS12File(args[1], "", "", nullptr, yes, nullptr), "certificate");
    std::map<std::string, std::string> is{{"GRIDSQUARE", args[3]}};
    if (n == 6) is.insert({{"CQZ", args[4]}, {"ITUZ", args[5]}});
    tQSL_Cert* certificates;
    int found = 0;
    check(tqsl_selectCertificates(&certificates, &found, "N0CALL", 291, nullptr, nullptr, 1), "certificate");
    tQSL_Converter log;
    check(tqsl_beginADIFConverter(&log, args[2], certificates, found, place(is)), "log");
    tqsl_setConverterAllowDuplicates(log, true);
    for (;;) {
        if (const char* text = tqsl_getConverterGABBI(log)) {
            std::fputs(text, stdout);
            continue;
        }
        const int why = tQSL_Error;
        if (why == TQSL_NO_ERROR) return 0;
        if (why == TQSL_SIGNINIT_ERROR) {
            tQSL_Cert mine;
            tqsl_getConverterCert(log, &mine);
            check(tqsl_beginSigning(mine, nullptr, nullptr, nullptr), "signing");
            continue;
        }
        int line = 0;
        tqsl_getConverterLine(log, &line);
        std::fprintf(stderr, "line %d of the log isn't taken\n", line);
        if (why != TQSL_ADIF_ERROR && why != TQSL_CUSTOM_ERROR && why != TQSL_DUPLICATE_QSO) return 1;
        tQSL_Error = TQSL_NO_ERROR;
    }
}
