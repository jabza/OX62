// Who is sending, from the words alone.
#include "callsigns.hpp"

#include "check.hpp"

using namespace ox::morse;
namespace {
struct Read {
    std::string text;
    std::vector<float> likely;
    operator Heard() const { return {text, likely}; }
};
// The reader isn't sure of the small letters.
Read read(std::string_view text) {
    Read r;
    for (const char c : text) {
        const bool small = c >= 'a' && c <= 'z';
        r.text += small ? static_cast<char>(c - 'a' + 'A') : c;
        r.likely.push_back(small ? -.4f : -.01f);
    }
    return r;
}
// "DL0CALL cq" when it was read twice, "DL0CALL? cq" when once.
std::string from(std::vector<std::string_view> texts, bool ended = true) {
    std::vector<Read> reads;
    for (const auto text : texts) reads.push_back(read(text));
    const std::vector<Heard> lines(reads.begin(), reads.end());
    const auto sender = sender_in(lines, ended);
    if (!sender) return "";
    const char* how[] = {"cq", "de", "alone"};
    return sender->call + (sender->certain ? " " : "? ") + how[int(sender->how)];
}
}  // namespace

int main() {
    CHECK_EQ(from({"CQ CQ DE DL0CALL DL0CALL K"}), "DL0CALL cq");
    CHECK_EQ(from({"CQ CQ DE DL0CALL K"}), "DL0CALL? cq");
    CHECK_EQ(from({"N0CALL DE DL0CALL UR 599"}), "DL0CALL? de");
    CHECK_EQ(from({"CQ TEST DL0CALL DL0CALL TEST"}), "DL0CALL cq");
    CHECK_EQ(from({"CQ SOTA DE DL0CALL/P DL0CALL/P K"}), "DL0CALL/P cq");
    CHECK_EQ(from({"CQ DE F/DL0CALL F/DL0CALL K"}), "F/DL0CALL cq");

    // Whom they call isn't the one who sends, however often it's said.
    CHECK_EQ(from({"DL0CALL DL0CALL DE OK0CALL K"}), "OK0CALL? de");
    CHECK_EQ(from({"DL0CALL 599 599 K"}), "");
    CHECK_EQ(from({"CQ DL0CALL DE OK0CALL OK0CALL K"}), "OK0CALL cq");
    CHECK_EQ(from({"DL0CALL DL0CALL 5NN TU"}), "");

    // The last one who said so, also when the callsign came twice in two messages.
    CHECK_EQ(from({"CQ DE DL0CALL K", "DL0CALL DE OK0CALL OK0CALL K"}), "OK0CALL de");
    CHECK_EQ(from({"DL0CALL DE OK0CALL OK0CALL K", "OK0CALL DE DL0CALL GE"}), "DL0CALL de");
    CHECK_EQ(from({"CQ DE DL0CALL K", "R R 599"}), "DL0CALL? cq");

    // Alone: an answer to a CQ.
    CHECK_EQ(from({"OK0CALL OK0CALL"}), "OK0CALL alone");
    CHECK_EQ(from({"OK0CALL"}), "OK0CALL? alone");
    CHECK_EQ(from({"OK0CALL DL0CALL"}), "");

    // Read badly once more: it stays the one that was read twice.
    CHECK_EQ(from({"CQ DE DL0CALL DL0CALL K", "CQ DE DL0CAL K"}), "DL0CALL cq");
    CHECK_EQ(from({"CQ DE DL0CALL DL0CALL K", "CQ DE DL0CAWL K"}), "DL0CALL cq");
    CHECK_EQ(from({"CQ DE DL0CALL DL0CALL K", "CQ DE DL0CA K"}), "DL0CALL cq");
    CHECK_EQ(from({"CQ DE DL0CALL DL0CALL K", "DL0CALL DE OK0CALL K"}), "OK0CALL? de");

    // Read once, it's only taken when the reader is sure of it; one doubtful letter is still sure enough.
    CHECK_EQ(from({"CQ CQ DE dl0call K"}), "");
    CHECK_EQ(from({"CQ CQ DE DL0CALl K"}), "DL0CALL? cq");
    CHECK_EQ(from({"CQ CQ DE DL0Call K"}), "");
    CHECK_EQ(from({"ok0call"}), "");
    // Twice the same counts, sure or not.
    CHECK_EQ(from({"CQ CQ DE dl0call dl0call K"}), "DL0CALL cq");
    CHECK_EQ(from({"CQ CQ DE DL0CALL DL0CALL K", "CQ DE dl0ca K"}), "DL0CALL cq");
    // A doubtful one changes nothing: whoever was there before is still the last one known.
    CHECK_EQ(from({"DL0CALL DE OK0CALL K", "OK0CALL DE dl1call K"}), "OK0CALL de");

    // In a contest TEST also ends a call, and those who answer come right after it.
    CHECK_EQ(from({"TU DL0CALL TEST"}), "DL0CALL? cq");
    CHECK_EQ(from({"TU DL0CALL TEST PA0CALL PA0CALL"}), "DL0CALL? cq");
    CHECK_EQ(from({"CQ TEST DL0CALL DL0CALL TEST OK0CALL OK0CALL 5NN 14 TU DL0CALL TEST PA0CALL PA0CALL"}),
             "DL0CALL cq");
    // In one breath with the CQ: that one answers it.
    CHECK_EQ(from({"CQ CQ DE DL0CALL DL0CALL K DL0CALL DE OK0CALL OK0CALL K"}), "OK0CALL de");
    CHECK_EQ(from({"CQ DE DL0CALL DE DL0CALL K"}), "DL0CALL cq");
    // Nothing but a callsign can still become a call to that one.
    CHECK_EQ(from({"DL0CALL DL0CALL"}, false), "DL0CALL? alone");
    CHECK_EQ(from({"DL0CALL DL0CALL K"}), "DL0CALL alone");
    CHECK_EQ(from({"DL0CALL DL0CALL 5NN 14"}, false), "");
    CHECK_EQ(from({"DL0CALL DL0CALL", "K TU"}, false), "DL0CALL alone");
    CHECK_EQ(from({"CQ DE DL0CALL DL0CALL K"}, false), "DL0CALL cq");
    // The one called has the beginning of the caller's.
    CHECK_EQ(from({"N0C N0C DE N0CAL K"}), "N0CAL? de");

    const auto certain = [](std::string_view text) {
        const Read r = read(text);
        std::string all;
        for (const Call& c : calls_in(r)) all += r.text.substr(c.start, c.length) + (c.certain ? "! " : " ");
        return all;
    };
    CHECK_EQ(certain("DL0CALL DE OK0CALL K"), "DL0CALL OK0CALL! ");
    CHECK_EQ(certain("DL0CALL DE ok0call K"), "DL0CALL OK0CALL ");

    for (auto nothing :
         {"", " ", "DE", "CQ", "DE DE", "CQ CQ CQ DX", "DE HANS", "CQ A B C D E DL0CALL", "TEST", "DE  "})
        CHECK_EQ(from({nothing}), "");
    CHECK_EQ(from({}), "");
    return checks_failed();
}
