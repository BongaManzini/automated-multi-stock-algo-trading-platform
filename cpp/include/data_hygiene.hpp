#pragma once

#include "ibroker.hpp"
#include "models.hpp"
#include <string>
#include <vector>

namespace algo {

class DataHygiene {
public:
    // Rejects look-ahead bias (non-monotonic timestamps or future bars)
    static bool validate_point_in_time(const std::vector<OHLCV>& candles, std::string& error_out);

    // Adjusts historical OHLCV bars prior to split_index by split_ratio (e.g. 4.0 for 4-for-1 split)
    static void adjust_for_split(std::vector<OHLCV>& candles, size_t split_index, double split_ratio);

    // Normalizes order quantity to broker precision (fractional shares for Alpaca, 0.01 lot step for MT4/MT5)
    static double normalize_quantity(double raw_qty, BrokerProvider provider);
};

} // namespace algo
