#pragma once
#include <chrono>
#include <cstdint>
#include <string>

namespace arb {

enum class Venue : std::uint8_t { Kalshi = 0, Polymarket = 1 };

inline const char* venue_name(Venue v) { return v == Venue::Kalshi ? "kalshi" : "polymarket"; }

using Clock = std::chrono::steady_clock;

struct TopOfBook {
    int yes_bid = 0;
    int yes_ask = 100;
    int yes_bid_size = 0;
    int yes_ask_size = 0;
    std::uint64_t seq = 0;
    Clock::time_point updated{};

    int no_ask() const { return 100 - yes_bid; }
    int no_ask_size() const { return yes_bid_size; }
};

struct QuoteUpdate {
    Venue venue;
    std::string market;
    TopOfBook top;
    Clock::time_point received;
};

}
