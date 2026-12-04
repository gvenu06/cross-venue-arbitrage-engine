#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "arb/types.hpp"

namespace arb {

struct ResolutionRules {
    std::string subject;
    std::string metric;
    std::string comparator;
    std::optional<double> threshold;
    std::string source;
    std::int64_t resolves_at = 0;
    std::string timezone = "UTC";
    bool inclusive = true;
};

struct Contract {
    Venue venue;
    std::string id;
    std::string title;
    ResolutionRules rules;
};

struct RuleCheck {
    bool same = true;
    std::vector<std::string> reasons;
};

struct RuleCheckConfig {
    std::int64_t max_time_skew_secs = 3600;
    double threshold_tolerance = 1e-9;
};

std::string normalize(const std::string& s);
RuleCheck compare_rules(const ResolutionRules& a, const ResolutionRules& b, const RuleCheckConfig& cfg = {});

}
