#include "arb/feeds.hpp"

#include <cmath>
#include <nlohmann/json.hpp>

namespace arb {

using json = nlohmann::json;

int price_to_cents(double p) { return static_cast<int>(std::lround(p * 100.0)); }

namespace {
double as_number(const json& j) {
    if (j.is_string()) return std::stod(j.get<std::string>());
    return j.get<double>();
}
}

std::string KalshiFeed::subscribe_message(const std::vector<std::string>& tickers, int id) {
    json j = {{"id", id}, {"cmd", "subscribe"}, {"params", {{"channels", {"orderbook_delta"}}, {"market_tickers", tickers}}}};
    return j.dump();
}

std::vector<QuoteUpdate> KalshiFeed::on_message(std::string_view raw) {
    std::vector<QuoteUpdate> out;
    auto now = Clock::now();
    json j = json::parse(raw, nullptr, false);
    if (j.is_discarded() || !j.contains("type")) return out;
    const std::string& type = j["type"].get_ref<const std::string&>();
    if (type != "orderbook_snapshot" && type != "orderbook_delta") return out;
    if (j.contains("sid") && j.contains("seq")) {
        int sid = j["sid"].get<int>();
        auto seq = j["seq"].get<std::uint64_t>();
        auto it = last_seq_.find(sid);
        if (it != last_seq_.end() && type == "orderbook_delta" && seq != it->second + 1) ++gaps_;
        last_seq_[sid] = seq;
    }
    const json& m = j.at("msg");
    std::string ticker = m.at("market_ticker").get<std::string>();
    LevelBook& book = books_[ticker];
    if (type == "orderbook_snapshot") {
        book.clear();
        if (m.contains("yes"))
            for (const auto& lv : m["yes"]) book.set_yes_bid(lv[0].get<int>(), lv[1].get<int>());
        if (m.contains("no"))
            for (const auto& lv : m["no"]) book.set_no_bid(lv[0].get<int>(), lv[1].get<int>());
    } else {
        int price = m.at("price").get<int>();
        int delta = m.at("delta").get<int>();
        if (m.at("side").get_ref<const std::string&>() == "yes") book.add_yes_bid(price, delta);
        else book.add_no_bid(price, delta);
    }
    out.push_back({Venue::Kalshi, std::move(ticker), book.top(), now});
    return out;
}

std::string PolymarketFeed::subscribe_message(const std::vector<std::string>& asset_ids) {
    json j = {{"assets_ids", asset_ids}, {"type", "market"}};
    return j.dump();
}

std::vector<QuoteUpdate> PolymarketFeed::on_message(std::string_view raw) {
    std::vector<QuoteUpdate> out;
    auto now = Clock::now();
    json j = json::parse(raw, nullptr, false);
    if (j.is_discarded()) return out;
    auto handle = [&](const json& e) {
        if (!e.contains("event_type")) return;
        const std::string& type = e["event_type"].get_ref<const std::string&>();
        auto apply = [&](const std::string& asset, const json& lv, const std::string& side) {
            LevelBook& book = books_[asset];
            int c = price_to_cents(as_number(lv.at("price")));
            int sz = static_cast<int>(as_number(lv.at("size")));
            if (side == "BUY") book.set_yes_bid(c, sz);
            else book.set_no_bid(100 - c, sz);
        };
        if (type == "book") {
            std::string asset = e.at("asset_id").get<std::string>();
            LevelBook& book = books_[asset];
            book.clear();
            for (const auto& lv : e.value("bids", json::array())) apply(asset, lv, "BUY");
            for (const auto& lv : e.value("asks", json::array())) apply(asset, lv, "SELL");
            out.push_back({Venue::Polymarket, asset, book.top(), now});
        } else if (type == "price_change") {
            if (e.contains("price_changes")) {
                for (const auto& ch : e["price_changes"]) {
                    std::string asset = ch.at("asset_id").get<std::string>();
                    apply(asset, ch, ch.at("side").get<std::string>());
                    out.push_back({Venue::Polymarket, asset, books_[asset].top(), now});
                }
            } else if (e.contains("changes")) {
                std::string asset = e.at("asset_id").get<std::string>();
                for (const auto& ch : e["changes"]) apply(asset, ch, ch.at("side").get<std::string>());
                out.push_back({Venue::Polymarket, asset, books_[asset].top(), now});
            }
        }
    };
    if (j.is_array())
        for (const auto& e : j) handle(e);
    else
        handle(j);
    return out;
}

}
