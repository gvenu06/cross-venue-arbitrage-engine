#include <cstdio>

#include "arb/matcher.hpp"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s pairs.json\n", argv[0]);
        return 1;
    }
    auto pairs = arb::load_candidate_pairs(argv[1]);
    auto rep = arb::validate_pairs(pairs);
    for (auto& p : rep.accepted) std::printf("OK      %-28s %s\n", p.kalshi.id.c_str(), p.polymarket.title.c_str());
    for (auto& [p, c] : rep.rejected) {
        std::printf("REJECT  %-28s %s\n", p.kalshi.id.c_str(), p.polymarket.title.c_str());
        for (auto& r : c.reasons) std::printf("          %s\n", r.c_str());
    }
    std::printf("%zu candidates, %zu accepted, %zu rejected (%.0f%%)\n", pairs.size(), rep.accepted.size(),
                rep.rejected.size(), pairs.empty() ? 0.0 : 100.0 * rep.rejected.size() / pairs.size());
}
