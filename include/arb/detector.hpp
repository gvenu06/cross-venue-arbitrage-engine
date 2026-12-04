#pragma once
#include <algorithm>
#include <optional>
#include <string>

#include "arb/fees.hpp"
#include "arb/types.hpp"

namespace arb {

struct Opportunity {
    std::size_t pair_index;
    Venue buy_yes_on;
    Venue buy_no_on;
    int yes_price;
    int no_price;
    int contracts;
    double edge_cents_per_contract;
    double total_edge_cents;
};

struct DetectorConfig {
    double min_edge_cents = 1.0;
    int max_contracts = 500;
};

class Detector {
public:
    Detector(DetectorConfig cfg = {}, FeeModel fees = {}) : cfg_(cfg), fees_(fees) {}

    std::optional<Opportunity> check(std::size_t pair, const TopOfBook& kalshi, const TopOfBook& poly) const {
        auto a = evaluate(pair, Venue::Kalshi, kalshi, Venue::Polymarket, poly);
        auto b = evaluate(pair, Venue::Polymarket, poly, Venue::Kalshi, kalshi);
        if (a && b) return a->total_edge_cents >= b->total_edge_cents ? a : b;
        return a ? a : b;
    }

private:
    std::optional<Opportunity> evaluate(std::size_t pair, Venue yes_v, const TopOfBook& yes_book, Venue no_v,
                                        const TopOfBook& no_book) const {
        int yes_px = yes_book.yes_ask;
        int no_px = no_book.no_ask();
        int size = std::min({yes_book.yes_ask_size, no_book.no_ask_size(), cfg_.max_contracts});
        if (size <= 0 || yes_px <= 0 || yes_px >= 100 || no_px <= 0 || no_px >= 100) return std::nullopt;
        double gross = 100.0 - yes_px - no_px;
        if (gross <= 0) return std::nullopt;
        double fees = fees_.fee_cents(yes_v, yes_px, size) + fees_.fee_cents(no_v, no_px, size);
        double edge = gross - fees / size;
        if (edge < cfg_.min_edge_cents) return std::nullopt;
        return Opportunity{pair, yes_v, no_v, yes_px, no_px, size, edge, edge * size};
    }

    DetectorConfig cfg_;
    FeeModel fees_;
};

}
