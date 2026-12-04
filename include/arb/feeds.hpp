#pragma once
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "arb/book.hpp"
#include "arb/types.hpp"

namespace arb {

class KalshiFeed {
public:
    static std::string subscribe_message(const std::vector<std::string>& tickers, int id = 1);
    std::vector<QuoteUpdate> on_message(std::string_view raw);
    std::uint64_t gaps() const { return gaps_; }

private:
    std::unordered_map<std::string, LevelBook> books_;
    std::unordered_map<int, std::uint64_t> last_seq_;
    std::uint64_t gaps_ = 0;
};

class PolymarketFeed {
public:
    static std::string subscribe_message(const std::vector<std::string>& asset_ids);
    std::vector<QuoteUpdate> on_message(std::string_view raw);

private:
    std::unordered_map<std::string, LevelBook> books_;
};

int price_to_cents(double p);

}
