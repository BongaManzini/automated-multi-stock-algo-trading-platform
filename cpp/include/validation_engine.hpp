#pragma once

#include "models.hpp"
#include <vector>

namespace algo {

struct MonteCarloResult {
    int iterations = 0;
    double median_return_pct = 0.0;
    double p95_max_drawdown_pct = 0.0;
    int worst_losing_streak = 0;
    double risk_of_ruin_pct = 0.0;
};

struct WalkForwardResult {
    int folds = 0;
    int profitable_folds = 0;
    double avg_oos_expectancy = 0.0;
    double avg_oos_sharpe = 0.0;
    bool passed_wfo = false;
};

class ValidationEngine {
public:
    static MonteCarloResult run_monte_carlo(
        const std::vector<double>& trade_returns_pct,
        int iterations = 500,
        double ruin_drawdown_pct = 20.0,
        unsigned int seed = 42
    );

    static WalkForwardResult run_walk_forward(
        const std::vector<OHLCV>& candles,
        const StrategyParams& params,
        int folds = 4
    );
};

} // namespace algo
