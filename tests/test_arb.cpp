#include <gtest/gtest.h>

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

#include "arb/detector.hpp"
#include "arb/engine.hpp"
#include "arb/feeds.hpp"
#include "arb/kalshi_auth.hpp"
#include "arb/rules.hpp"
#include "arb/ws_client.hpp"

using namespace arb;

namespace {
ResolutionRules btc_rules() {
    ResolutionRules r;
    r.subject = "Bitcoin";
    r.metric = "price USD";
    r.comparator = ">";
    r.threshold = 100000;
    r.source = "Coinbase BTC-USD";
    r.resolves_at = 1767225600;
    return r;
}

TopOfBook top(int bid, int bid_sz, int ask, int ask_sz) {
    TopOfBook t;
    t.yes_bid = bid;
    t.yes_bid_size = bid_sz;
    t.yes_ask = ask;
    t.yes_ask_size = ask_sz;
    return t;
}
}

TEST(Rules, IdenticalRulesMatch) { EXPECT_TRUE(compare_rules(btc_rules(), btc_rules()).same); }

TEST(Rules, NormalizesCaseAndPunctuation) {
    auto b = btc_rules();
    b.source = "coinbase  btc/usd";
    EXPECT_TRUE(compare_rules(btc_rules(), b).same);
}

TEST(Rules, RejectsDifferentThreshold) {
    auto b = btc_rules();
    b.threshold = 105000;
    auto r = compare_rules(btc_rules(), b);
    EXPECT_FALSE(r.same);
    ASSERT_EQ(r.reasons.size(), 1u);
    EXPECT_NE(r.reasons[0].find("threshold"), std::string::npos);
}

TEST(Rules, RejectsDifferentSourceAndTime) {
    auto b = btc_rules();
    b.source = "Binance BTCUSDT";
    b.resolves_at += 86400;
    auto r = compare_rules(btc_rules(), b);
    EXPECT_FALSE(r.same);
    EXPECT_EQ(r.reasons.size(), 2u);
}

TEST(Rules, RejectsInclusivenessMismatch) {
    auto b = btc_rules();
    b.inclusive = false;
    EXPECT_FALSE(compare_rules(btc_rules(), b).same);
}

TEST(Detector, FindsCrossVenueGap) {
    Detector d({0.5, 1000});
    auto k = top(60, 100, 40, 100);
    auto p = top(55, 100, 58, 100);
    auto o = d.check(0, k, p);
    ASSERT_TRUE(o.has_value());
    EXPECT_EQ(o->buy_yes_on, Venue::Kalshi);
    EXPECT_EQ(o->yes_price, 40);
    EXPECT_EQ(o->no_price, 45);
    EXPECT_EQ(o->contracts, 100);
    EXPECT_GT(o->edge_cents_per_contract, 0);
    EXPECT_LT(o->edge_cents_per_contract, 15);
}

TEST(Detector, FeesKillThinEdge) {
    Detector d({0.5, 1000});
    auto k = top(48, 100, 50, 100);
    auto p = top(51, 100, 53, 100);
    EXPECT_FALSE(d.check(0, k, p).has_value());
}

TEST(Detector, NoTradeWithoutSize) {
    Detector d;
    auto k = top(60, 0, 40, 0);
    auto p = top(55, 0, 58, 0);
    EXPECT_FALSE(d.check(0, k, p).has_value());
}

TEST(KalshiFeed, SnapshotAndDelta) {
    KalshiFeed f;
    auto u = f.on_message(R"({"type":"orderbook_snapshot","sid":1,"seq":1,"msg":{"market_ticker":"T","yes":[[40,10],[42,5]],"no":[[55,7]]}})");
    ASSERT_EQ(u.size(), 1u);
    EXPECT_EQ(u[0].top.yes_bid, 42);
    EXPECT_EQ(u[0].top.yes_ask, 45);
    EXPECT_EQ(u[0].top.yes_ask_size, 7);
    u = f.on_message(R"({"type":"orderbook_delta","sid":1,"seq":2,"msg":{"market_ticker":"T","price":42,"delta":-5,"side":"yes"}})");
    EXPECT_EQ(u[0].top.yes_bid, 40);
    f.on_message(R"({"type":"orderbook_delta","sid":1,"seq":4,"msg":{"market_ticker":"T","price":41,"delta":1,"side":"yes"}})");
    EXPECT_EQ(f.gaps(), 1u);
}

TEST(PolymarketFeed, BookAndPriceChange) {
    PolymarketFeed f;
    auto u = f.on_message(R"([{"event_type":"book","asset_id":"A","bids":[{"price":"0.31","size":"100"}],"asks":[{"price":"0.35","size":"80.5"}]}])");
    ASSERT_EQ(u.size(), 1u);
    EXPECT_EQ(u[0].top.yes_bid, 31);
    EXPECT_EQ(u[0].top.yes_ask, 35);
    EXPECT_EQ(u[0].top.yes_ask_size, 80);
    u = f.on_message(R"({"event_type":"price_change","price_changes":[{"asset_id":"A","price":"0.33","size":"20","side":"BUY"}]})");
    EXPECT_EQ(u[0].top.yes_bid, 33);
    u = f.on_message(R"({"event_type":"price_change","price_changes":[{"asset_id":"A","price":"0.35","size":"0","side":"SELL"}]})");
    EXPECT_EQ(u[0].top.yes_ask, 100);
}

TEST(WebSocket, FrameRoundTrip) {
    for (std::size_t n : {5u, 200u, 70000u}) {
        std::string payload(n, 'q');
        auto enc = ws::encode_frame(ws::Opcode::Text, payload, true, 0xA1B2C3D4);
        ws::Frame f;
        EXPECT_EQ(ws::decode_frame(enc, f), enc.size());
        EXPECT_EQ(f.payload, payload);
        EXPECT_EQ(f.op, ws::Opcode::Text);
        ws::Frame partial;
        EXPECT_EQ(ws::decode_frame(std::string_view(enc).substr(0, enc.size() - 1), partial), 0u);
    }
}

TEST(WebSocket, AcceptKeyMatchesRfcExample) {
    EXPECT_EQ(ws::accept_key("dGhlIHNhbXBsZSBub25jZQ=="), "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
}

TEST(Url, Parses) {
    auto u = Url::parse("wss://api.example.com/trade-api/ws/v2");
    EXPECT_EQ(u.host, "api.example.com");
    EXPECT_EQ(u.port, "443");
    EXPECT_EQ(u.path, "/trade-api/ws/v2");
}

TEST(KalshiAuth, SignatureVerifies) {
    EVP_PKEY* key = EVP_RSA_gen(2048);
    BIO* bio = BIO_new(BIO_s_mem());
    PEM_write_bio_PrivateKey(bio, key, nullptr, nullptr, 0, nullptr, nullptr);
    char* data;
    long len = BIO_get_mem_data(bio, &data);
    std::string pem(data, len);
    BIO_free(bio);

    KalshiSigner s("kid", pem);
    auto h = s.headers("GET", "/trade-api/ws/v2", 1700000000000);
    EXPECT_EQ(h["KALSHI-ACCESS-KEY"], "kid");
    std::string msg = "1700000000000GET/trade-api/ws/v2";
    std::string b64 = h["KALSHI-ACCESS-SIGNATURE"];
    std::vector<unsigned char> sig(b64.size());
    int n = EVP_DecodeBlock(sig.data(), reinterpret_cast<const unsigned char*>(b64.data()), static_cast<int>(b64.size()));
    std::size_t pad = std::count(b64.begin(), b64.end(), '=');
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    EVP_PKEY_CTX* pctx = nullptr;
    EVP_DigestVerifyInit(ctx, &pctx, EVP_sha256(), nullptr, key);
    EVP_PKEY_CTX_set_rsa_padding(pctx, RSA_PKCS1_PSS_PADDING);
    EVP_PKEY_CTX_set_rsa_pss_saltlen(pctx, RSA_PSS_SALTLEN_DIGEST);
    int ok = EVP_DigestVerify(ctx, sig.data(), n - pad, reinterpret_cast<const unsigned char*>(msg.data()), msg.size());
    EVP_MD_CTX_free(ctx);
    EVP_PKEY_free(key);
    EXPECT_EQ(ok, 1);
}

TEST(Engine, RoutesOncePerQuoteVersion) {
    PaperRouter router;
    MarketPair mp;
    mp.kalshi.id = "K";
    mp.polymarket.id = "P";
    Engine e({mp}, router, {0.5, 1000});
    auto now = Clock::now();
    e.on_update({Venue::Kalshi, "K", top(60, 100, 40, 100), now});
    EXPECT_EQ(router.fills(), 0u);
    e.on_update({Venue::Polymarket, "P", top(55, 100, 58, 100), now});
    EXPECT_EQ(router.fills(), 1u);
    e.on_update({Venue::Polymarket, "OTHER", top(55, 100, 58, 100), now});
    EXPECT_EQ(router.fills(), 1u);
}
