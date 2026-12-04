#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <thread>

#include <nlohmann/json.hpp>

#include "arb/engine.hpp"
#include "arb/feeds.hpp"

using json = nlohmann::json;

namespace {

std::vector<std::string> kalshi_stream(std::size_t pairs, std::size_t n, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::vector<std::string> out;
    for (std::size_t p = 0; p < pairs; ++p) {
        json snap = {{"type", "orderbook_snapshot"}, {"sid", 1}, {"seq", out.size() + 1},
                     {"msg", {{"market_ticker", "KX-" + std::to_string(p)},
                              {"yes", {{48, 200}, {47, 300}}},
                              {"no", {{50, 200}, {49, 300}}}}}};
        out.push_back(snap.dump());
    }
    while (out.size() < n) {
        json d = {{"type", "orderbook_delta"}, {"sid", 1}, {"seq", out.size() + 1},
                  {"msg", {{"market_ticker", "KX-" + std::to_string(rng() % pairs)},
                           {"price", static_cast<int>(40 + rng() % 15)},
                           {"delta", static_cast<int>(rng() % 200) - 100},
                           {"side", rng() & 1 ? "yes" : "no"}}}};
        out.push_back(d.dump());
    }
    return out;
}

std::vector<std::string> poly_stream(std::size_t pairs, std::size_t n, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::vector<std::string> out;
    char buf[16];
    for (std::size_t p = 0; p < pairs; ++p) {
        json book = {{"event_type", "book"}, {"asset_id", "PM-" + std::to_string(p)},
                     {"bids", {{{"price", "0.47"}, {"size", "250"}}}},
                     {"asks", {{{"price", "0.50"}, {"size", "250"}}}}};
        out.push_back(book.dump());
    }
    while (out.size() < n) {
        std::snprintf(buf, sizeof(buf), "0.%02d", static_cast<int>(40 + rng() % 15));
        json ch = {{"event_type", "price_change"},
                   {"price_changes", {{{"asset_id", "PM-" + std::to_string(rng() % pairs)}, {"price", buf},
                                       {"size", std::to_string(rng() % 300)}, {"side", rng() & 1 ? "BUY" : "SELL"}}}}};
        out.push_back(ch.dump());
    }
    return out;
}

std::vector<arb::MarketPair> make_pairs(std::size_t n) {
    std::vector<arb::MarketPair> out;
    for (std::size_t p = 0; p < n; ++p) {
        arb::MarketPair mp;
        mp.kalshi = {arb::Venue::Kalshi, "KX-" + std::to_string(p), "", {}};
        mp.polymarket = {arb::Venue::Polymarket, "PM-" + std::to_string(p), "", {}};
        out.push_back(mp);
    }
    return out;
}

}

int main(int argc, char** argv) {
    std::size_t per_feed = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 200'000;
    double rate = argc > 2 ? std::atof(argv[2]) : 0;
    std::size_t pairs = 50;
    auto ks = kalshi_stream(pairs, per_feed, 1);
    auto ps = poly_stream(pairs, per_feed, 2);

    arb::PaperRouter router;
    arb::Engine engine(make_pairs(pairs), router);
    arb::UpdateQueue queue;
    std::atomic<bool> running{true};
    std::thread det([&] { engine.run(queue, running); });

    auto pace = [&](std::size_t i, std::chrono::steady_clock::time_point t0) {
        if (rate <= 0) return;
        auto due = t0 + std::chrono::nanoseconds(static_cast<std::int64_t>(i * 1e9 / rate));
        while (std::chrono::steady_clock::now() < due) {
        }
    };
    auto t0 = std::chrono::steady_clock::now();
    std::thread k([&] {
        arb::KalshiFeed f;
        for (std::size_t i = 0; i < ks.size(); ++i) {
            pace(i, t0);
            auto u = f.on_message(ks[i]);
            queue.push_many(u);
        }
    });
    std::thread p([&] {
        arb::PolymarketFeed f;
        for (std::size_t i = 0; i < ps.size(); ++i) {
            pace(i, t0);
            auto u = f.on_message(ps[i]);
            queue.push_many(u);
        }
    });
    k.join();
    p.join();
    double feed_secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    while (engine.stats().updates < ks.size() + ps.size()) std::this_thread::yield();
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    running = false;
    queue.wake();
    det.join();

    auto ns = engine.stats().detect_ns;
    std::sort(ns.begin(), ns.end());
    auto pct = [&](double q) { return ns.empty() ? 0u : ns[static_cast<std::size_t>(q * (ns.size() - 1))]; };
    std::size_t total = ks.size() + ps.size();
    std::printf("messages=%zu feeds=2 pairs=%zu target_rate=%s\n", total, pairs,
                rate > 0 ? (std::to_string(static_cast<int>(rate)) + "/s per feed").c_str() : "max");
    std::printf("throughput=%.0f msgs/s (feeds done in %.2fs, all detected in %.2fs)\n", total / secs, feed_secs, secs);
    std::printf("parse-to-detect latency: p50=%.1fus p99=%.1fus p99.9=%.1fus\n", pct(0.5) / 1e3, pct(0.99) / 1e3,
                pct(0.999) / 1e3);
    std::printf("opportunities=%llu paper_pnl=$%.2f\n", (unsigned long long)engine.stats().opportunities,
                router.pnl_cents() / 100.0);
}
