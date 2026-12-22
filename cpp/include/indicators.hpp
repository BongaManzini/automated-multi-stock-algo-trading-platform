#pragma once

#include "models.hpp"
#include <vector>

namespace algo {

class IndicatorsEngine {
public:
    static std::optional<double> compute_sma(const std::vector<double>& values, int period);
    static std::vector<double> compute_ema_series(const std::vector<double>& values, int period);
    static std::optional<double> compute_rsi(const std::vector<double>& closes, int period = 14);
    static IndicatorSnapshot compute_latest(const std::vector<OHLCV>& candles, const StrategyParams& params);
    static StrategyEvaluation evaluate_strategy(const std::vector<OHLCV>& candles, const StrategyParams& params);
};

} // namespace algo
