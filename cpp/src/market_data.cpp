#include "market_data.hpp"
#include "data_hygiene.hpp"
#include "http_client.hpp"
#include "json_min.hpp"
#include "mql5_bridge.hpp"
#include "universe.hpp"

#include <algorithm>

namespace algo {

namespace {

std::string map_alpaca_timeframe(const std::string& tf) {
    if (tf == "1m") return "1Min";
    if (tf == "5m") return "5Min";
    if (tf == "15m") return "15Min";
    if (tf == "1h") return "1Hour";
    if (tf == "1d") return "1Day";
    return "5Min";
}

std::string map_metaapi_timeframe(const std::string& tf) {
    if (tf == "1m" || tf == "5m" || tf == "15m" || tf == "1h") return tf;
    if (tf == "1d") return "1d";
    return "5m";
}

bool is_crypto_symbol(const std::string& sym) {
    return sym.find('/') != std::string::npos ||
           sym.find("BTC") != std::string::npos ||
           sym.find("ETH") != std::string::npos;
}

std::string normalize_alpaca_sym(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), ::toupper);
    if (s == "BTC_USD") return "BTC/USD";
    if (s == "ETH_USD") return "ETH/USD";
    return s;
}

} // namespace

std::vector<OHLCV> MarketDataFetcher::parse_alpaca_bars_json(
    const std::string& json_body,
    const std::string& symbol
) {
    std::vector<OHLCV> out;
    try {
        auto root = json::parse(json_body);
        const auto& bars_obj = root.get("bars");
        const auto& arr = bars_obj.contains(symbol)
            ? bars_obj.get(symbol).as_array()
            : (!bars_obj.as_object().empty() ? bars_obj.as_object().begin()->second.as_array() : json::Array{});

        for (const auto& b : arr) {
            OHLCV c;
            c.time = b.get("t").as_string();
            c.open = b.get("o").as_number();
            c.high = b.get("h").as_number();
            c.low = b.get("l").as_number();
            c.close = b.get("c").as_number();
            c.volume = b.get("v").as_number();
            if (c.close > 0.0) out.push_back(std::move(c));
        }
    } catch (...) {}
    return out;
}

std::vector<OHLCV> MarketDataFetcher::parse_metaapi_candles_json(const std::string& json_body) {
    std::vector<OHLCV> out;
    try {
        auto root = json::parse(json_body);
        for (const auto& b : root.as_array()) {
            OHLCV c;
            c.time = b.get("time").as_string();
            c.open = b.get("open").as_number();
            c.high = b.get("high").as_number();
            c.low = b.get("low").as_number();
            c.close = b.get("close").as_number();
            c.volume = b.get("tickVolume").as_number(b.get("volume").as_number(1.0));
            if (c.close > 0.0) out.push_back(std::move(c));
        }
    } catch (...) {}
    return out;
}

std::vector<OHLCV> MarketDataFetcher::fetch_candles(
    const BrokerAccount& account,
    const std::string& symbol,
    const std::string& timeframe,
    int limit,
    std::string& error_out
) {
    error_out.clear();

    if (account.provider == BrokerProvider::ALPACA_PAPER || account.provider == BrokerProvider::ALPACA_LIVE) {
        if (account.api_key.empty() || account.api_secret.empty()) {
            error_out = "Missing Alpaca API credentials";
            return {};
        }
        std::string sym = normalize_alpaca_sym(symbol);
        std::string tf = map_alpaca_timeframe(timeframe);
        auto sym_info = MarketUniverse::classify_symbol(symbol);
        bool is_crypto = (sym_info.asset_class == AssetClass::CRYPTO) || is_crypto_symbol(sym);
        std::string url = is_crypto
            ? "https://data.alpaca.markets/v1beta3/crypto/us/bars?symbols=" + sym + "&timeframe=" + tf + "&limit=" + std::to_string(limit)
            : "https://data.alpaca.markets/v2/stocks/bars?symbols=" + sym + "&timeframe=" + tf + "&limit=" + std::to_string(limit) + "&adjustment=all&feed=iex";

        auto resp = HttpClient::request("GET", url, {
            {"APCA-API-KEY-ID", account.api_key},
            {"APCA-API-SECRET-KEY", account.api_secret}
        });
        if (!resp.error.empty()) {
            error_out = resp.error;
            return {};
        }
        if (!resp.ok()) {
            error_out = "Alpaca MarketData HTTP " + std::to_string(resp.status_code) + ": " + resp.body;
            return {};
        }

        auto bars = parse_alpaca_bars_json(resp.body, sym);
        std::string hygiene_err;
        if (!bars.empty() && !DataHygiene::validate_point_in_time(bars, hygiene_err)) {
            error_out = hygiene_err;
            return {};
        }
        return bars;
    }

    if (account.provider == BrokerProvider::METAAPI_MT4 || account.provider == BrokerProvider::METAAPI_MT5) {
        if (account.api_key.empty() || account.account_id.empty()) {
            error_out = "Missing MetaApi auth token or accountId";
            return {};
        }
        std::string tf = map_metaapi_timeframe(timeframe);
        std::string url = "https://mt-market-data-client-api-v1.new-york.agiliumtrade.ai/users/current/accounts/" +
                          account.account_id + "/historical-market-data/symbols/" + symbol +
                          "/timeframes/" + tf + "/candles?limit=" + std::to_string(limit);

        auto resp = HttpClient::request("GET", url, {
            {"auth-token", account.api_key}
        });
        if (!resp.error.empty()) {
            error_out = resp.error;
            return {};
        }
        if (!resp.ok()) {
            error_out = "MetaApi MarketData HTTP " + std::to_string(resp.status_code) + ": " + resp.body;
            return {};
        }

        auto bars = parse_metaapi_candles_json(resp.body);
        std::string hygiene_err;
        if (!bars.empty() && !DataHygiene::validate_point_in_time(bars, hygiene_err)) {
            error_out = hygiene_err;
            return {};
        }
        return bars;
    }

    if (account.provider == BrokerProvider::MQL5_EA_BRIDGE_HOOK) {
        auto bars = Mql5BridgeState::instance().get_candles(symbol, timeframe);
        if (bars.empty()) {
            error_out = "No MT5 bridge candles synced yet for " + symbol + " (" + timeframe + ")";
        }
        return bars;
    }

    error_out = "Unsupported provider for market data";
    return {};
}

} // namespace algo
