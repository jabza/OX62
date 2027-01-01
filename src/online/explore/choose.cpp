#include "choose.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <tuple>

namespace ox::online::explore {
namespace {
constexpr int most_of_a_kind = 2;
constexpr std::array at_least_one{"station", "mystery", "air_sea", "time", "digital", "morse", "voice"};

// Takes the best ones out of rest, which is in order, until there are as many as wanted.
Ideas next_page(Ideas& rest, size_t wanted, bool varied) {
    Ideas page;
    std::map<std::string, int> have;
    const auto take = [&](Ideas::iterator it) {
        ++have[it->kind];
        page.push_back(std::move(*it));
        rest.erase(it);
    };
    if (varied)
        for (const char* kind : at_least_one) {
            const auto it =
                std::find_if(rest.begin(), rest.end(), [&](const Idea& i) { return i.kind == kind; });
            if (it != rest.end() && page.size() < wanted) take(it);
        }
    // Any kind again when there is nothing else left.
    for (const bool any : {!varied, true})
        for (auto it = rest.begin(); it != rest.end() && page.size() < wanted;) {
            const auto at = it - rest.begin();
            if (any || have[it->kind] < most_of_a_kind)
                take(it), it = rest.begin() + at;
            else
                ++it;
        }
    return page;
}
}  // namespace

bool belongs_to(const Idea& i, const std::string& show) {
    if (show == "stations") return i.kind == "station" || i.kind == "local" || i.kind == "time";
    if (show == "ham") return i.kind == "voice" || i.kind == "morse" || i.kind == "digital";
    if (show == "mysteries") return i.kind == "mystery";
    return show == "everything" || i.kind == show;
}

Ideas choose(Ideas ideas, bool varied, const std::set<std::string>& explored) {
    const auto order = [&](const Idea& a, const Idea& b) {
        const auto key = [&](const Idea& i) {
            return std::tuple(explored.contains(i.id), -i.bars, -i.unusual);
        };
        return key(a) < key(b);
    };
    std::stable_sort(ideas.begin(), ideas.end(), order);
    Ideas weak, strong, all;
    for (Idea& i : ideas) (i.bars == 1 ? weak : strong).push_back(std::move(i));
    while (!strong.empty() || !weak.empty()) {
        Ideas page = next_page(strong, at_once - !weak.empty(), varied);
        std::stable_sort(page.begin(), page.end(), order);
        if (!weak.empty()) {
            page.push_back(std::move(weak.front()));
            page.back().long_shot = true;
            weak.erase(weak.begin());
        }
        for (Idea& i : page) all.push_back(std::move(i));
        // After the strong ones it's over: a page of long shots is no use to anybody.
        if (strong.empty()) break;
    }
    return all;
}
}  // namespace ox::online::explore
