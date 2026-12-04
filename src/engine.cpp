#include "arb/engine.hpp"

#include <chrono>

namespace arb {

void PaperRouter::submit(const Opportunity& opp, const MarketPair& pair) {
    ++fills_;
    pnl_cents_ += opp.total_edge_cents;
    if (on_fill) on_fill(opp, pair);
}

void UpdateQueue::push(QuoteUpdate u) {
    {
        std::lock_guard lk(mu_);
        q_.push_back(std::move(u));
    }
    cv_.notify_one();
}

void UpdateQueue::push_many(std::vector<QuoteUpdate>& us) {
    if (us.empty()) return;
    {
        std::lock_guard lk(mu_);
        for (auto& u : us) q_.push_back(std::move(u));
    }
    cv_.notify_one();
}

bool UpdateQueue::pop(QuoteUpdate& out, const std::atomic<bool>& running) {
    std::unique_lock lk(mu_);
    cv_.wait(lk, [&] { return !q_.empty() || !running.load(); });
    if (q_.empty()) return false;
    out = std::move(q_.front());
    q_.pop_front();
    return true;
}

void UpdateQueue::wake() { cv_.notify_all(); }

Engine::Engine(std::vector<MarketPair> pairs, Router& router, DetectorConfig cfg)
    : pairs_(std::move(pairs)), state_(pairs_.size()), router_(router), detector_(cfg) {
    for (std::size_t i = 0; i < pairs_.size(); ++i) {
        by_kalshi_[pairs_[i].kalshi.id].push_back(i);
        by_poly_[pairs_[i].polymarket.id].push_back(i);
    }
}

bool Engine::on_update(const QuoteUpdate& u) {
    ++stats_.updates;
    auto& index = u.venue == Venue::Kalshi ? by_kalshi_ : by_poly_;
    auto it = index.find(u.market);
    if (it == index.end()) return false;
    bool found = false;
    for (std::size_t i : it->second) {
        PairState& s = state_[i];
        if (u.venue == Venue::Kalshi) {
            s.kalshi = u.top;
            s.have_kalshi = true;
        } else {
            s.poly = u.top;
            s.have_poly = true;
        }
        ++s.version;
        if (!s.have_kalshi || !s.have_poly) continue;
        auto opp = detector_.check(i, s.kalshi, s.poly);
        stats_.detect_ns.push_back(static_cast<std::uint32_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - u.received).count()));
        if (opp && s.traded_version != s.version) {
            s.traded_version = s.version;
            ++stats_.opportunities;
            router_.submit(*opp, pairs_[i]);
            found = true;
        }
    }
    return found;
}

void Engine::run(UpdateQueue& q, const std::atomic<bool>& running) {
    QuoteUpdate u;
    while (q.pop(u, running)) on_update(u);
}

std::vector<std::string> Engine::kalshi_tickers() const {
    std::vector<std::string> out;
    for (auto& [k, _] : by_kalshi_) out.push_back(k);
    return out;
}

std::vector<std::string> Engine::polymarket_assets() const {
    std::vector<std::string> out;
    for (auto& [k, _] : by_poly_) out.push_back(k);
    return out;
}

}
