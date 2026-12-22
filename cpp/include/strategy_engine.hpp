#pragma once

#include "models.hpp"
#include <string>
#include <vector>

namespace algo {

class RegimeClassifier {
public:
    static MarketRegime classify(const std::vector<OHLCV>& htf_candles);
};

class StrategyMatrix {
public:
    static std::vector<Signal> evaluate_all(
        const std::string& symbol,
        const std::vector<OHLCV>& htf_candles,
        const std::vector<OHLCV>& ltf_candles,
        const StrategyParams& params,
        const OrderFlowContext& order_flow = {}
    );

    static Signal select_best_signal(const std::vector<Signal>& signals);
};

} // namespace algo
