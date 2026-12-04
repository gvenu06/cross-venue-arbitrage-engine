#include "arb/matcher.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace arb {

namespace {
Contract parse_contract(const nlohmann::json& j, Venue v) {
    Contract c;
    c.venue = v;
    c.id = j.at("id").get<std::string>();
    c.title = j.value("title", "");
    const auto& r = j.at("rules");
    c.rules.subject = r.value("subject", "");
    c.rules.metric = r.value("metric", "");
    c.rules.comparator = r.value("comparator", "");
    if (r.contains("threshold") && !r["threshold"].is_null()) c.rules.threshold = r["threshold"].get<double>();
    c.rules.source = r.value("source", "");
    c.rules.resolves_at = r.value("resolves_at", std::int64_t{0});
    c.rules.timezone = r.value("timezone", "UTC");
    c.rules.inclusive = r.value("inclusive", true);
    return c;
}
}

std::vector<MarketPair> load_candidate_pairs(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    nlohmann::json j = nlohmann::json::parse(f);
    std::vector<MarketPair> out;
    for (const auto& p : j.at("pairs"))
        out.push_back({parse_contract(p.at("kalshi"), Venue::Kalshi), parse_contract(p.at("polymarket"), Venue::Polymarket)});
    return out;
}

MatchReport validate_pairs(const std::vector<MarketPair>& candidates, const RuleCheckConfig& cfg) {
    MatchReport rep;
    for (const auto& p : candidates) {
        auto check = compare_rules(p.kalshi.rules, p.polymarket.rules, cfg);
        if (check.same) rep.accepted.push_back(p);
        else rep.rejected.emplace_back(p, std::move(check));
    }
    return rep;
}

}
