#include "validation_engine.hpp"
#include "strategy_engine.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>

namespace algo {

MonteCarloResult ValidationEngine::run_monte_carlo(
    const std::vector<double>& trade_returns_pct,
    int iterations,
    double ruin_drawdown_pct,
    unsigned int seed
) {
    MonteCarloResult out;
    out.iterations = iterations;
    if (trade_returns_pct.empty() || iterations <= 0) return out;

    std::mt19937 rng(seed);
    std::vector<double> final_returns;
    std::vector<double> max_drawdowns;
    final_returns.reserve(static_cast<size_t>(iterations));
    max_drawdowns.reserve(static_cast<size_t>(iterations));

    int ruin_count = 0;
    int worst_streak = 0;

    std::vector<double> seq = trade_returns_pct;
    for (int it = 0; it < iterations; ++it) {
        std::shuffle(seq.begin(), seq.end(), rng);

        double equity = 100.0;
        double peak = 100.0;
        double max_dd = 0.0;
        int streak = 0;

        for (double r_pct : seq) {
            equity *= (1.0 + r_pct / 100.0);
            if (equity > peak) peak = equity;
            double dd = ((peak - equity) / peak) * 100.0;
            if (dd > max_dd) max_dd = dd;

            if (r_pct < 0.0) {
                ++streak;
                worst_streak = std::max(worst_streak, streak);
            } else {
                streak = 0;
            }
        }

        if (max_dd >= ruin_drawdown_pct) ++ruin_count;
        final_returns.push_back(equity - 100.0);
        max_drawdowns.push_back(max_dd);
    }

    std::sort(final_returns.begin(), final_returns.end());
    std::sort(max_drawdowns.begin(), max_drawdowns.end());

    out.median_return_pct = final_returns[final_returns.size() / 2];
    size_t p95_idx = std::min(max_drawdowns.size() - 1, static_cast<size_t>(max_drawdowns.size() * 0.95));
    out.p95_max_drawdown_pct = max_drawdowns[p95_idx];
    out.worst_losing_streak = worst_streak;
    out.risk_of_ruin_pct = (static_cast<double>(ruin_count) / iterations) * 100.0;
    return out;
}

WalkForwardResult ValidationEngine::run_walk_forward(
    const std::vector<OHLCV>& candles,
    const StrategyParams& params,
    int folds
) {
    WalkForwardResult res;
    res.folds = folds;
    if (candles.size() < 60 || folds <= 0) return res;

    size_t fold_size = candles.size() / static_cast<size_t>(folds);
    if (fold_size < 10) return res;

    double total_exp = 0.0;
    double total_sharpe = 0.0;
    int valid_folds = 0;

    for (int f = 0; f < folds; ++f) {
        size_t oos_start = static_cast<size_t>(f) * fold_size;
        size_t oos_end = (f == folds - 1) ? candles.size() : (oos_start + fold_size);
        if (oos_start < 25) continue;

        std::vector<double> oos_returns;
        for (size_t i = oos_start; i + 1 < oos_end; ++i) {
            std::vector<OHLCV> window(candles.begin(), candles.begin() + static_cast<long>(i + 1));
            auto sigs = StrategyMatrix::evaluate_all("WFO", window, window, params);
            auto best = StrategyMatrix::select_best_signal(sigs);
            if (best.side == SignalType::BUY || best.side == SignalType::SELL) {
                double next_ret = (candles[i + 1].close - candles[i].close) / candles[i].close;
                double signed_ret = (best.side == SignalType::BUY) ? next_ret : -next_ret;
                oos_returns.push_back(signed_ret * 100.0);
            }
        }

        if (!oos_returns.empty()) {
            double mean = std::accumulate(oos_returns.begin(), oos_returns.end(), 0.0) / oos_returns.size();
            double sq = 0.0;
            for (double r : oos_returns) sq += (r - mean) * (r - mean);
            double sd = std::sqrt(sq / std::max<size_t>(1, oos_returns.size()));
            double sharpe = sd > 1e-9 ? (mean / sd) * std::sqrt(252.0) : 0.0;

            total_exp += mean;
            total_sharpe += sharpe;
            if (mean > 0.0) ++res.profitable_folds;
            ++valid_folds;
        }
    }

    if (valid_folds > 0) {
        res.avg_oos_expectancy = total_exp / valid_folds;
        res.avg_oos_sharpe = total_sharpe / valid_folds;
        res.passed_wfo = (res.profitable_folds >= (valid_folds / 2 + 1)) && (res.avg_oos_expectancy > 0.0);
    }
    return res;
}

} // namespace algo
