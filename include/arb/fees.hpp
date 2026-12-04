#pragma once
#include <cmath>

#include "arb/types.hpp"

namespace arb {

struct FeeModel {
    double kalshi_taker_rate = 0.07;
    double polymarket_taker_rate = 0.0;

    double fee_cents(Venue v, int price_cents, int contracts) const {
        double p = price_cents / 100.0;
        double rate = v == Venue::Kalshi ? kalshi_taker_rate : polymarket_taker_rate;
        double dollars = rate * contracts * p * (1.0 - p);
        if (v == Venue::Kalshi) dollars = std::ceil(dollars * 100.0 - 1e-9) / 100.0;
        return dollars * 100.0;
    }
};

}
