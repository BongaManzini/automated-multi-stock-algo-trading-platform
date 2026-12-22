#include "indicators.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace algo {

std::optional<double> IndicatorsEngine::compute_sma(const std::vector<double>& values, int period) {
    if (period <= 0 || static_cast<int>(values.size()) < period) {
        return std::nullopt;
    }
    double sum = 0.0;
    for (size_t i = values.size() - period; i < values.size(); ++i) {
        sum += values[i];
    }
    return sum / period;
}

std::vector<double> IndicatorsEngine::compute_ema_series(const std::vector<double>& values, int period) {
    std::vector<double> result;
    if (values.empty() || period <= 0) return result;
    result.resize(values.size());
    double k = 2.0 / (period + 1.0);
    result[0] = values[0];
    for (size_t i = 1; i < values.size(); ++i) {
        result[i] = values[i] * k + result[i - 1] * (1.0 - k);
    }
    return result;
}

std::optional<double> IndicatorsEngine::compute_rsi(const std::vector<double>& closes, int period) {
    if (period <= 0 || static_cast<int>(closes.size()) <= period) {
        return std::nullopt;
    }

    double avg_gain = 0.0;
    double avg_loss = 0.0;
    for (int i = 1; i <= period; ++i) {
        double diff = closes[i] - closes[i - 1];
        if (diff >= 0.0) avg_gain += diff;
        else avg_loss += -diff;
    }
    avg_gain /= period;
    avg_loss /= period;

    for (size_t i = static_cast<size_t>(period) + 1; i < closes.size(); ++i) {
        double diff = closes[i] - closes[i - 1];
        double gain = diff > 0.0 ? diff : 0.0;
        double loss = diff < 0.0 ? -diff : 0.0;
        avg_gain = (avg_gain * (period - 1) + gain) / period;
        avg_loss = (avg_loss * (period - 1) + loss) / period;
    }

    if (avg_loss == 0.0) return 100.0;
    double rs = avg_gain / avg_loss;
    return 100.0 - (100.0 / (1.0 + rs));
}

IndicatorSnapshot IndicatorsEngine::compute_latest(const std::vector<OHLCV>& candles, const StrategyParams& params) {
    IndicatorSnapshot snap;
    if (candles.empty()) return snap;

    std::vector<double> closes;
    closes.reserve(candles.size());
    for (const auto& c : candles) closes.push_back(c.close);

    snap.sma_short = compute_sma(closes, params.sma_short_period);
    snap.sma_long = compute_sma(closes, params.sma_long_period);
    snap.rsi = compute_rsi(closes, params.rsi_period);

    auto ema_short = compute_ema_series(closes, params.sma_short_period);
    if (!ema_short.empty()) snap.ema = ema_short.back();

    // MACD
    if (static_cast<int>(closes.size()) >= params.macd_slow) {
        auto fast = compute_ema_series(closes, params.macd_fast);
        auto slow = compute_ema_series(closes, params.macd_slow);
        std::vector<double> macd_series(closes.size());
        for (size_t i = 0; i < closes.size(); ++i) {
            macd_series[i] = fast[i] - slow[i];
        }
        auto signal_series = compute_ema_series(macd_series, params.macd_signal);
        snap.macd_line = macd_series.back();
        snap.macd_signal = signal_series.back();
        snap.macd_histogram = macd_series.back() - signal_series.back();
    }

    // Bollinger Bands (20-period)
    const int bb_period = 20;
    if (static_cast<int>(closes.size()) >= bb_period) {
        double mean = *compute_sma(closes, bb_period);
        double sq_sum = 0.0;
        for (size_t i = closes.size() - bb_period; i < closes.size(); ++i) {
            double d = closes[i] - mean;
            sq_sum += d * d;
        }
        double stddev = std::sqrt(sq_sum / bb_period);
        snap.bb_middle = mean;
        snap.bb_upper = mean + 2.0 * stddev;
        snap.bb_lower = mean - 2.0 * stddev;
    }

    // ATR (14-period)
    const int atr_period = 14;
    if (static_cast<int>(candles.size()) > atr_period) {
        double atr_sum = 0.0;
        for (size_t i = candles.size() - atr_period; i < candles.size(); ++i) {
            double tr1 = candles[i].high - candles[i].low;
            double tr2 = std::abs(candles[i].high - candles[i - 1].close);
            double tr3 = std::abs(candles[i].low - candles[i - 1].close);
            atr_sum += std::max({tr1, tr2, tr3});
        }
        snap.atr = atr_sum / atr_period;
    }

    return snap;
}

StrategyEvaluation IndicatorsEngine::evaluate_strategy(const std::vector<OHLCV>& candles, const StrategyParams& params) {
    StrategyEvaluation eval;
    eval.latest = compute_latest(candles, params);

    if (candles.size() < 2) {
        eval.reason = "Insufficient candle history";
        return eval;
    }

    std::vector<OHLCV> prev_candles(candles.begin(), candles.end() - 1);
    auto prev = compute_latest(prev_candles, params);

    int buy_score = 0;
    int sell_score = 0;
    std::string reasons;

    if (eval.latest.sma_short && eval.latest.sma_long && prev.sma_short && prev.sma_long) {
        bool golden_cross = (*prev.sma_short <= *prev.sma_long) && (*eval.latest.sma_short > *eval.latest.sma_long);
        bool death_cross = (*prev.sma_short >= *prev.sma_long) && (*eval.latest.sma_short < *eval.latest.sma_long);
        if (golden_cross) {
            buy_score += 2;
            reasons += "Golden Cross; ";
        } else if (death_cross) {
            sell_score += 2;
            reasons += "Death Cross; ";
        } else if (*eval.latest.sma_short > *eval.latest.sma_long) {
            buy_score += 1;
        } else {
            sell_score += 1;
        }
    }

    if (eval.latest.rsi) {
        if (*eval.latest.rsi <= params.rsi_oversold) {
            buy_score += 2;
            reasons += "RSI Oversold; ";
        } else if (*eval.latest.rsi >= params.rsi_overbought) {
            sell_score += 2;
            reasons += "RSI Overbought; ";
        }
    }

    if (eval.latest.macd_histogram && prev.macd_histogram) {
        if (*prev.macd_histogram <= 0.0 && *eval.latest.macd_histogram > 0.0) {
            buy_score += 2;
            reasons += "MACD Bullish Flip; ";
        } else if (*prev.macd_histogram >= 0.0 && *eval.latest.macd_histogram < 0.0) {
            sell_score += 2;
            reasons += "MACD Bearish Flip; ";
        }
    }

    if (buy_score >= 3 && buy_score > sell_score) {
        eval.signal = SignalType::BUY;
    } else if (sell_score >= 3 && sell_score > buy_score) {
        eval.signal = SignalType::SELL;
    } else {
        eval.signal = SignalType::HOLD;
    }

    eval.reason = reasons.empty() ? "No confluence trigger" : reasons;
    return eval;
}

} // namespace algo
