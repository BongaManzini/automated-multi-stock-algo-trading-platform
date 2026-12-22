#include "strategy_engine.hpp"
#include "indicators.hpp"

#include <algorithm>
#include <cmath>

namespace algo {

MarketRegime RegimeClassifier::classify(const std::vector<OHLCV>& htf_candles) {
    if (htf_candles.size() < 20) {
        return MarketRegime::CONSOLIDATING_CHOP;
    }

    std::vector<double> closes;
    closes.reserve(htf_candles.size());
    for (const auto& c : htf_candles) closes.push_back(c.close);

    auto ema9 = IndicatorsEngine::compute_ema_series(closes, 9);
    auto ema21 = IndicatorsEngine::compute_ema_series(closes, 21);
    auto ema50 = IndicatorsEngine::compute_ema_series(closes, 50);
    auto ema200 = IndicatorsEngine::compute_ema_series(closes, 200);

    double price = closes.back();
    double e9 = ema9.back();
    double e21 = ema21.back();
    double e50 = ema50.back();
    double e200 = ema200.back();

    // Check swing structure over last 12 bars (2 halves of 6 bars)
    size_t n = htf_candles.size();
    size_t half = std::min<size_t>(6, n / 2);
    double prev_high = htf_candles[n - 2 * half].high;
    double prev_low = htf_candles[n - 2 * half].low;
    for (size_t i = n - 2 * half; i < n - half; ++i) {
        prev_high = std::max(prev_high, htf_candles[i].high);
        prev_low = std::min(prev_low, htf_candles[i].low);
    }

    double curr_high = htf_candles[n - half].high;
    double curr_low = htf_candles[n - half].low;
    for (size_t i = n - half; i < n; ++i) {
        curr_high = std::max(curr_high, htf_candles[i].high);
        curr_low = std::min(curr_low, htf_candles[i].low);
    }

    bool lower_highs_lower_lows = (curr_high < prev_high) && (curr_low < prev_low);
    bool higher_highs_higher_lows = (curr_high > prev_high) && (curr_low > prev_low);

    // Regime A: Sustained Downtrend (LH/LL + Price < 50 EMA & 200 EMA)
    if (price < e50 && price < e200 && (lower_highs_lower_lows || e9 < e21)) {
        return MarketRegime::SUSTAINED_DOWNTREND;
    }

    // Regime B: Intraday Trending (Clean EMA separation & directional structure)
    double ema_spread_pct = std::abs(e9 - e21) / std::max(1e-9, price);
    bool aligned_bull = (e9 > e21 && e21 > e50 && higher_highs_higher_lows);
    bool aligned_bear = (e9 < e21 && e21 < e50 && lower_highs_lower_lows);
    if ((aligned_bull || aligned_bear) && ema_spread_pct > 0.0015) {
        return MarketRegime::INTRADAY_TRENDING;
    }

    // Regime C: Consolidating / Ranging Chop
    return MarketRegime::CONSOLIDATING_CHOP;
}

} // namespace algo
