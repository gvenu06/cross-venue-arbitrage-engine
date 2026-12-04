#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <thread>

#include "arb/engine.hpp"
#include "arb/feeds.hpp"
#include "arb/kalshi_auth.hpp"
#include "arb/matcher.hpp"
#include "arb/ws_client.hpp"

namespace {
std::atomic<bool> g_running{true};
void on_signal(int) { g_running = false; }

const char* kKalshiWs = "wss://api.elections.kalshi.com/trade-api/ws/v2";
const char* kKalshiPath = "/trade-api/ws/v2";
const char* kPolyWs = "wss://ws-subscriptions-clob.polymarket.com/ws/market";

std::string read_file(const std::string& p) {
    std::ifstream f(p);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

template <typename Connect>
void feed_loop(const char* name, Connect connect) {
    int backoff_ms = 500;
    while (g_running) {
        try {
            connect();
            backoff_ms = 500;
        } catch (const std::exception& e) {
            std::fprintf(stderr, "[%s] %s, reconnecting in %dms\n", name, e.what(), backoff_ms);
        }
        if (!g_running) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(backoff_ms));
        backoff_ms = std::min(backoff_ms * 2, 30000);
    }
}
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s pairs.json\n", argv[0]);
        return 1;
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    auto report = arb::validate_pairs(arb::load_candidate_pairs(argv[1]));
    std::printf("pairs: %zu accepted, %zu rejected\n", report.accepted.size(), report.rejected.size());
    for (auto& [p, check] : report.rejected) {
        std::printf("  reject %s / %s\n", p.kalshi.id.c_str(), p.polymarket.id.c_str());
        for (auto& r : check.reasons) std::printf("    - %s\n", r.c_str());
    }
    if (report.accepted.empty()) return 0;

    const char* key_id = std::getenv("KALSHI_KEY_ID");
    const char* key_path = std::getenv("KALSHI_KEY_PATH");
    if (!key_id || !key_path) {
        std::fprintf(stderr, "set KALSHI_KEY_ID and KALSHI_KEY_PATH\n");
        return 1;
    }
    arb::KalshiSigner signer(key_id, read_file(key_path));

    arb::PaperRouter router;
    router.on_fill = [](const arb::Opportunity& o, const arb::MarketPair& p) {
        std::printf("ARB %s yes@%d on %s + no@%d on %s x%d edge=%.2fc/contract total=$%.2f\n", p.kalshi.id.c_str(),
                    o.yes_price, arb::venue_name(o.buy_yes_on), o.no_price, arb::venue_name(o.buy_no_on), o.contracts,
                    o.edge_cents_per_contract, o.total_edge_cents / 100.0);
        std::fflush(stdout);
    };
    arb::Engine engine(report.accepted, router);
    arb::UpdateQueue queue;

    std::thread kalshi([&] {
        feed_loop("kalshi", [&] {
            arb::WebSocketClient ws;
            auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::system_clock::now().time_since_epoch()).count();
            ws.connect(kKalshiWs, signer.headers("GET", kKalshiPath, now));
            ws.send_text(arb::KalshiFeed::subscribe_message(engine.kalshi_tickers()));
            arb::KalshiFeed feed;
            ws.run([&](std::string_view m) {
                auto ups = feed.on_message(m);
                queue.push_many(ups);
            }, [] { return g_running.load(); });
        });
    });
    std::thread poly([&] {
        feed_loop("polymarket", [&] {
            arb::WebSocketClient ws;
            ws.connect(kPolyWs);
            ws.send_text(arb::PolymarketFeed::subscribe_message(engine.polymarket_assets()));
            arb::PolymarketFeed feed;
            ws.run([&](std::string_view m) {
                auto ups = feed.on_message(m);
                queue.push_many(ups);
            }, [] { return g_running.load(); });
        });
    });
    std::thread detector([&] { engine.run(queue, g_running); });

    while (g_running) std::this_thread::sleep_for(std::chrono::milliseconds(200));
    queue.wake();
    kalshi.join();
    poly.join();
    detector.join();
    std::printf("updates=%llu opportunities=%llu paper_pnl=$%.2f\n", (unsigned long long)engine.stats().updates,
                (unsigned long long)engine.stats().opportunities, router.pnl_cents() / 100.0);
}
