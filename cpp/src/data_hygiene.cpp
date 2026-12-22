#include "data_hygiene.hpp"

#include <algorithm>
#include <cmath>

namespace algo {

bool DataHygiene::validate_point_in_time(const std::vector<OHLCV>& candles, std::string& error_out) {
    if (candles.empty()) {
        error_out = "Empty candle series";
        return false;
    }
    for (size_t i = 0; i < candles.size(); ++i) {
        if (candles[i].close <= 0.0 || candles[i].high < candles[i].low) {
            error_out = "Corrupt OHLCV bar at index " + std::to_string(i);
            return false;
        }
        if (i > 0 && !candles[i].time.empty() && !candles[i - 1].time.empty() &&
            candles[i].time < candles[i - 1].time) {
            error_out = "Look-ahead/ordering violation at index " + std::to_string(i);
            return false;
        }
    }
    return true;
}

void DataHygiene::adjust_for_split(std::vector<OHLCV>& candles, size_t split_index, double split_ratio) {
    if (split_ratio <= 0.0 || split_index > candles.size()) return;
    for (size_t i = 0; i < split_index; ++i) {
        candles[i].open /= split_ratio;
        candles[i].high /= split_ratio;
        candles[i].low /= split_ratio;
        candles[i].close /= split_ratio;
        candles[i].volume *= split_ratio;
    }
}

double DataHygiene::normalize_quantity(double raw_qty, BrokerProvider provider) {
    if (raw_qty <= 0.0) return 0.0;
    if (provider == BrokerProvider::METAAPI_MT4 || provider == BrokerProvider::METAAPI_MT5) {
        // Standard FX/CFD micro-lot step = 0.01
        double lots = std::floor(raw_qty * 100.0) / 100.0;
        return std::max(0.01, lots);
    }
    // Alpaca supports fractional shares to 4 decimals (or whole shares)
    return std::floor(raw_qty * 10000.0) / 10000.0;
}

} // namespace algo
