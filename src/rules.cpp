#include "arb/rules.hpp"

#include <cctype>
#include <cmath>
#include <sstream>

namespace arb {

std::string normalize(const std::string& s) {
    std::string out;
    bool space = false;
    for (unsigned char c : s) {
        if (std::isalnum(c)) {
            if (space && !out.empty()) out.push_back(' ');
            out.push_back(static_cast<char>(std::tolower(c)));
            space = false;
        } else {
            space = true;
        }
    }
    return out;
}

RuleCheck compare_rules(const ResolutionRules& a, const ResolutionRules& b, const RuleCheckConfig& cfg) {
    RuleCheck r;
    auto fail = [&](std::string why) {
        r.same = false;
        r.reasons.push_back(std::move(why));
    };
    if (normalize(a.subject) != normalize(b.subject)) fail("subject differs: '" + a.subject + "' vs '" + b.subject + "'");
    if (normalize(a.metric) != normalize(b.metric)) fail("metric differs: '" + a.metric + "' vs '" + b.metric + "'");
    if (a.comparator != b.comparator) fail("comparator differs: " + a.comparator + " vs " + b.comparator);
    else if (a.inclusive != b.inclusive) fail("boundary inclusiveness differs");
    if (a.threshold.has_value() != b.threshold.has_value()) {
        fail("only one contract has a threshold");
    } else if (a.threshold && std::fabs(*a.threshold - *b.threshold) > cfg.threshold_tolerance) {
        std::ostringstream ss;
        ss << "threshold differs: " << *a.threshold << " vs " << *b.threshold;
        fail(ss.str());
    }
    if (normalize(a.source) != normalize(b.source)) fail("resolution source differs: '" + a.source + "' vs '" + b.source + "'");
    if (std::llabs(a.resolves_at - b.resolves_at) > cfg.max_time_skew_secs) {
        std::ostringstream ss;
        ss << "resolution time differs by " << std::llabs(a.resolves_at - b.resolves_at) << "s";
        fail(ss.str());
    }
    return r;
}

}
