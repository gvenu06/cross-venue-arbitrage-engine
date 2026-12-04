#pragma once
#include <string>
#include <vector>

#include "arb/rules.hpp"

namespace arb {

struct MarketPair {
    Contract kalshi;
    Contract polymarket;
};

struct MatchReport {
    std::vector<MarketPair> accepted;
    std::vector<std::pair<MarketPair, RuleCheck>> rejected;
};

std::vector<MarketPair> load_candidate_pairs(const std::string& path);
MatchReport validate_pairs(const std::vector<MarketPair>& candidates, const RuleCheckConfig& cfg = {});

}
