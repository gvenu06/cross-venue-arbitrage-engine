#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "arb/detector.hpp"
#include "arb/matcher.hpp"
#include "arb/types.hpp"

namespace arb {

class Router {
public:
    virtual ~Router() = default;
    virtual void submit(const Opportunity& opp, const MarketPair& pair) = 0;
};

class PaperRouter : public Router {
public:
    void submit(const Opportunity& opp, const MarketPair& pair) override;
    std::size_t fills() const { return fills_; }
    double pnl_cents() const { return pnl_cents_; }
    std::function<void(const Opportunity&, const MarketPair&)> on_fill;

private:
    std::size_t fills_ = 0;
    double pnl_cents_ = 0;
};

class UpdateQueue {
public:
    void push(QuoteUpdate u);
    void push_many(std::vector<QuoteUpdate>& us);
    bool pop(QuoteUpdate& out, const std::atomic<bool>& running);
    void wake();

private:
    std::mutex mu_;
    std::condition_variable cv_;
    std::deque<QuoteUpdate> q_;
};

struct LatencyStats {
    std::vector<std::uint32_t> detect_ns;
    std::uint64_t updates = 0;
    std::uint64_t opportunities = 0;
};

class Engine {
public:
    Engine(std::vector<MarketPair> pairs, Router& router, DetectorConfig cfg = {});

    bool on_update(const QuoteUpdate& u);
    void run(UpdateQueue& q, const std::atomic<bool>& running);

    const LatencyStats& stats() const { return stats_; }
    const std::vector<MarketPair>& pairs() const { return pairs_; }
    std::vector<std::string> kalshi_tickers() const;
    std::vector<std::string> polymarket_assets() const;

private:
    struct PairState {
        TopOfBook kalshi;
        TopOfBook poly;
        bool have_kalshi = false;
        bool have_poly = false;
        std::uint64_t traded_version = 0;
        std::uint64_t version = 0;
    };

    std::vector<MarketPair> pairs_;
    std::vector<PairState> state_;
    std::unordered_map<std::string, std::vector<std::size_t>> by_kalshi_;
    std::unordered_map<std::string, std::vector<std::size_t>> by_poly_;
    Router& router_;
    Detector detector_;
    LatencyStats stats_;
};

}
