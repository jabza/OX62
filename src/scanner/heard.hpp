#pragma once
// Where somebody was heard, and what is ignored, until the radio is switched off. One row for each frequency,
// whatever was scanned.
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace ox::scanner {
class Heard {
public:
    struct Row {
        int64_t hz = 0;
        std::string mode, name;
        int64_t last = 0;  // UTC seconds
        double peak_dbm = -200;
        int times = 0;
    };
    static constexpr size_t most = 100;

    // Somebody begins there. Their row comes first.
    Row& begin(int64_t hz, const std::string& mode, const std::string& name, double dbm, int64_t utc);
    void ignore(int64_t hz, bool on);
    bool ignored(int64_t hz) const { return ignored_.contains(hz); }

    const std::vector<Row>& rows() const { return rows_; }  // the latest first
    Row* find(int64_t hz);

private:
    std::vector<Row> rows_;
    std::set<int64_t> ignored_;
};
}  // namespace ox::scanner
