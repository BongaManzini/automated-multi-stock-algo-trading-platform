#pragma once

#include "ibroker.hpp"
#include "models.hpp"
#include <string>
#include <vector>

namespace algo {

class MarketDataFetcher {
public:
    static std::vector<OHLCV> fetch_candles(
        const BrokerAccount& account,
        const std::string& symbol,
        const std::string& timeframe,
        int limit,
        std::string& error_out
    );

    static std::vector<OHLCV> parse_alpaca_bars_json(
        const std::string& json_body,
        const std::string& symbol
    );

    static std::vector<OHLCV> parse_metaapi_candles_json(
        const std::string& json_body
    );
};

} // namespace algo
