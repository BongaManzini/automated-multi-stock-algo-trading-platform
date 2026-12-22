#include "strategy_engine.hpp"
#include "indicators.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace algo {

namespace {

double compute_vwap(const std::vector<OHLCV>& candles, size_t lookback = 30) {
    size_t start = candles.size() > lookback ? candles.size() - lookback : 0;
    double pv_sum = 0.0;
    double v_sum = 0.0;
    for (size_t i = start; i < candles.size(); ++i) {
        double typical = (candles[i].high + candles[i].low + candles[i].close) / 3.0;
        double vol = std::max(1.0, candles[i].volume);
        pv_sum += typical * vol;
        v_sum += vol;
    }
    return v_sum > 0.0 ? (pv_sum / v_sum) : candles.back().close;
}

double compute_vwap_stddev(const std::vector<OHLCV>& candles, double vwap, size_t lookback = 30) {
    size_t start = candles.size() > lookback ? candles.size() - lookback : 0;
    size_t count = candles.size() - start;
    if (count < 2) return 0.0;
    double sq = 0.0;
    for (size_t i = start; i < candles.size(); ++i) {
        double d = candles[i].close - vwap;
        sq += d * d;
    }
    return std::sqrt(sq / static_cast<double>(count));
}

} // namespace

std::vector<Signal> StrategyMatrix::evaluate_all(
    const std::string& symbol,
    const std::vector<OHLCV>& htf_candles,
    const std::vector<OHLCV>& ltf_candles,
    const StrategyParams& params,
    const OrderFlowContext& order_flow
) {
    std::vector<Signal> signals;
    if (ltf_candles.size() < 25) return signals;

    MarketRegime regime = RegimeClassifier::classify(
        htf_candles.empty() ? ltf_candles : htf_candles
    );

    std::vector<double> closes;
    closes.reserve(ltf_candles.size());
    for (const auto& c : ltf_candles) closes.push_back(c.close);

    auto ema9 = IndicatorsEngine::compute_ema_series(closes, 9);
    auto ema21 = IndicatorsEngine::compute_ema_series(closes, 21);
    auto ema50 = IndicatorsEngine::compute_ema_series(closes, 50);

    const auto& curr = ltf_candles.back();
    const auto& prev = ltf_candles[ltf_candles.size() - 2];
    double e9 = ema9.back();
    double e21 = ema21.back();
    double e50 = ema50.back();
    double vwap = compute_vwap(ltf_candles);
    double vwap_sd = compute_vwap_stddev(ltf_candles, vwap);

    // ========================================================================
    // REGIME A: Sustained Downtrend — NO blind "buy the dip" longs allowed!
    // ========================================================================
    if (regime == MarketRegime::SUSTAINED_DOWNTREND) {
        // Short-Biased Fade into 9/21/50 EMA resistance
        if (params.allow_short_fade_in_downtrend &&
            curr.high >= e21 && curr.close < e21 && curr.close < curr.open) {
            Signal s;
            s.symbol = symbol;
            s.strategy_id = "REGIME_A_SHORT_FADE";
            s.regime = regime;
            s.side = SignalType::SELL;
            s.entry_price = curr.close;
            s.stop_loss = std::max(curr.high, e50) * 1.002;
            double risk = std::max(1e-6, s.stop_loss - s.entry_price);
            s.take_profit = s.entry_price - 1.5 * risk;
            s.confidence_score = 0.78;
            s.invalidation_reason = "Price closes above 50 EMA resistance";
            signals.push_back(s);
        }

        // Optional Macro Accumulation ONLY at pre-defined multi-month support
        if (params.allow_macro_accumulation && params.macro_support_level &&
            curr.low <= *params.macro_support_level * 1.003 && curr.close > curr.open) {
            Signal s;
            s.symbol = symbol;
            s.strategy_id = "REGIME_A_MACRO_ACCUM";
            s.regime = regime;
            s.side = SignalType::BUY;
            s.entry_price = curr.close;
            s.stop_loss = *params.macro_support_level * 0.98;
            s.take_profit = e50;
            s.confidence_score = 0.62;
            s.invalidation_reason = "Breaks below pre-defined macro support";
            signals.push_back(s);
        }

        if (signals.empty()) {
            Signal hold;
            hold.symbol = symbol;
            hold.strategy_id = "REGIME_A_CAPITAL_PRESERVATION";
            hold.regime = regime;
            hold.side = SignalType::HOLD;
            hold.entry_price = curr.close;
            hold.confidence_score = 0.90;
            hold.invalidation_reason = "Downtrend active: blind buy-the-dip disabled";
            signals.push_back(hold);
        }
        return signals;
    }

    // ========================================================================
    // REGIME B: Intraday Trending
    // ========================================================================
    if (regime == MarketRegime::INTRADAY_TRENDING) {
        // Strategy 1: 9/21 EMA Dynamic Pullback Scalp (filtered by 50 EMA bias)
        bool bull_stack = (e9 > e21 && e21 > e50);
        bool bear_stack = (e9 < e21 && e21 < e50);

        if (bull_stack && prev.low <= e9 * 1.001 && curr.close > e9 && curr.close > curr.open) {
            Signal s;
            s.symbol = symbol;
            s.strategy_id = "STRAT_1_EMA_PULLBACK_SCALP";
            s.regime = regime;
            s.side = SignalType::BUY;
            s.entry_price = curr.close;
            s.stop_loss = std::min(prev.low, curr.low) * 0.999;
            double risk = std::max(1e-6, s.entry_price - s.stop_loss);
            s.take_profit = s.entry_price + 1.4 * risk; // 1.2R - 1.5R
            s.confidence_score = 0.80;
            s.invalidation_reason = "Break below micro-swing low or 21 EMA";
            signals.push_back(s);
        } else if (bear_stack && prev.high >= e9 * 0.999 && curr.close < e9 && curr.close < curr.open) {
            Signal s;
            s.symbol = symbol;
            s.strategy_id = "STRAT_1_EMA_PULLBACK_SCALP";
            s.regime = regime;
            s.side = SignalType::SELL;
            s.entry_price = curr.close;
            s.stop_loss = std::max(prev.high, curr.high) * 1.001;
            double risk = std::max(1e-6, s.stop_loss - s.entry_price);
            s.take_profit = s.entry_price - 1.4 * risk;
            s.confidence_score = 0.80;
            s.invalidation_reason = "Break above micro-swing high or 21 EMA";
            signals.push_back(s);
        }

        // Strategy 2: Opening Range Breakout (ORB)
        size_t orb_bars = static_cast<size_t>(std::max(1, params.orb_opening_bars));
        if (ltf_candles.size() > orb_bars + 2) {
            double orb_high = ltf_candles[0].high;
            double orb_low = ltf_candles[0].low;
            double orb_avg_vol = 0.0;
            for (size_t i = 0; i < orb_bars; ++i) {
                orb_high = std::max(orb_high, ltf_candles[i].high);
                orb_low = std::min(orb_low, ltf_candles[i].low);
                orb_avg_vol += ltf_candles[i].volume;
            }
            orb_avg_vol /= static_cast<double>(orb_bars);
            double orb_mid = (orb_high + orb_low) * 0.5;
            bool vol_expansion = curr.volume >= orb_avg_vol * 1.1;

            if (prev.close <= orb_high && curr.close > orb_high && vol_expansion) {
                Signal s;
                s.symbol = symbol;
                s.strategy_id = "STRAT_2_ORB_BREAKOUT";
                s.regime = regime;
                s.side = SignalType::BUY;
                s.entry_price = curr.close;
                s.stop_loss = orb_mid;
                double risk = std::max(1e-6, s.entry_price - s.stop_loss);
                s.take_profit = s.entry_price + 1.5 * risk;
                s.confidence_score = 0.82;
                s.invalidation_reason = "Re-entry below ORB midpoint";
                signals.push_back(s);
            } else if (prev.close >= orb_low && curr.close < orb_low && vol_expansion) {
                Signal s;
                s.symbol = symbol;
                s.strategy_id = "STRAT_2_ORB_BREAKOUT";
                s.regime = regime;
                s.side = SignalType::SELL;
                s.entry_price = curr.close;
                s.stop_loss = orb_mid;
                double risk = std::max(1e-6, s.stop_loss - s.entry_price);
                s.take_profit = s.entry_price - 1.5 * risk;
                s.confidence_score = 0.82;
                s.invalidation_reason = "Re-entry above ORB midpoint";
                signals.push_back(s);
            }
        }
    }

    // ========================================================================
    // REGIME C: Consolidating / Ranging Chop -> Strategy 3: VWAP Mean Reversion
    // ========================================================================
    if (regime == MarketRegime::CONSOLIDATING_CHOP && vwap_sd > 0.0) {
        double upper_band = vwap + 1.8 * vwap_sd;
        double lower_band = vwap - 1.8 * vwap_sd;

        if (curr.close <= lower_band && curr.close > curr.open) {
            Signal s;
            s.symbol = symbol;
            s.strategy_id = "STRAT_3_VWAP_MEAN_REVERSION";
            s.regime = regime;
            s.side = SignalType::BUY;
            s.entry_price = curr.close;
            s.stop_loss = lower_band - 0.8 * vwap_sd;
            s.take_profit = vwap;
            s.confidence_score = 0.74;
            s.invalidation_reason = "Band extension continues below -2.6 SD";
            signals.push_back(s);
        } else if (curr.close >= upper_band && curr.close < curr.open) {
            Signal s;
            s.symbol = symbol;
            s.strategy_id = "STRAT_3_VWAP_MEAN_REVERSION";
            s.regime = regime;
            s.side = SignalType::SELL;
            s.entry_price = curr.close;
            s.stop_loss = upper_band + 0.8 * vwap_sd;
            s.take_profit = vwap;
            s.confidence_score = 0.74;
            s.invalidation_reason = "Band extension continues above +2.6 SD";
            signals.push_back(s);
        }
    }

    // ========================================================================
    // Strategy 4: Order-Flow / Level Reaction Hook (if feed provides imbalance)
    // ========================================================================
    if (order_flow.available && std::abs(order_flow.bid_ask_imbalance) >= 0.35) {
        Signal s;
        s.symbol = symbol;
        s.strategy_id = "STRAT_4_ORDER_FLOW_IMBALANCE";
        s.regime = regime;
        s.side = order_flow.bid_ask_imbalance > 0 ? SignalType::BUY : SignalType::SELL;
        s.entry_price = curr.close;
        double range = std::max(1e-4, curr.high - curr.low);
        if (s.side == SignalType::BUY) {
            s.stop_loss = curr.close - 1.5 * range;
            s.take_profit = curr.close + 2.25 * range;
        } else {
            s.stop_loss = curr.close + 1.5 * range;
            s.take_profit = curr.close - 2.25 * range;
        }
        s.confidence_score = std::min(0.95, 0.65 + std::abs(order_flow.bid_ask_imbalance) * 0.4);
        s.invalidation_reason = "Order-flow delta flips against position";
        signals.push_back(s);
    }

    return signals;
}

Signal StrategyMatrix::select_best_signal(const std::vector<Signal>& signals) {
    Signal best;
    best.side = SignalType::HOLD;
    best.strategy_id = "NONE";
    best.confidence_score = 0.0;
    for (const auto& s : signals) {
        if (s.side != SignalType::HOLD && s.confidence_score > best.confidence_score) {
            best = s;
        }
    }
    if (best.side == SignalType::HOLD && !signals.empty()) {
        return signals.front();
    }
    return best;
}

} // namespace algo
