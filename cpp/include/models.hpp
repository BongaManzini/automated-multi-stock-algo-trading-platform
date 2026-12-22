#pragma once

#include <optional>
#include <string>
#include <vector>

namespace algo {

struct OHLCV {
    std::string time;
    double open = 0.0;
    double high = 0.0;
    double low = 0.0;
    double close = 0.0;
    double volume = 0.0;
};

struct IndicatorSnapshot {
    std::optional<double> sma_short;
    std::optional<double> sma_long;
    std::optional<double> ema;
    std::optional<double> ema_9;
    std::optional<double> ema_21;
    std::optional<double> ema_50;
    std::optional<double> ema_200;
    std::optional<double> rsi;
    std::optional<double> macd_line;
    std::optional<double> macd_signal;
    std::optional<double> macd_histogram;
    std::optional<double> bb_upper;
    std::optional<double> bb_middle;
    std::optional<double> bb_lower;
    std::optional<double> atr;
    std::optional<double> vwap;
};

enum class MarketRegime {
    SUSTAINED_DOWNTREND, // Regime A: Lower highs/lows, price < 50 EMA & 200 EMA
    INTRADAY_TRENDING,   // Regime B: Clean directional structure
    CONSOLIDATING_CHOP   // Regime C: Ranging / mean-reverting chop
};

inline std::string regime_to_string(MarketRegime r) {
    switch (r) {
        case MarketRegime::SUSTAINED_DOWNTREND: return "REGIME_A_SUSTAINED_DOWNTREND";
        case MarketRegime::INTRADAY_TRENDING:   return "REGIME_B_INTRADAY_TRENDING";
        case MarketRegime::CONSOLIDATING_CHOP:  return "REGIME_C_CONSOLIDATING_CHOP";
    }
    return "REGIME_C_CONSOLIDATING_CHOP";
}

enum class SignalType {
    HOLD,
    BUY,
    SELL
};

inline std::string signal_to_string(SignalType s) {
    switch (s) {
        case SignalType::BUY: return "BUY";
        case SignalType::SELL: return "SELL";
        case SignalType::HOLD: return "HOLD";
    }
    return "HOLD";
}

struct Signal {
    std::string symbol;
    std::string strategy_id;
    MarketRegime regime = MarketRegime::CONSOLIDATING_CHOP;
    SignalType side = SignalType::HOLD;
    double entry_price = 0.0;
    double stop_loss = 0.0;
    double take_profit = 0.0;
    double confidence_score = 0.0; // 0.0 to 1.0
    std::string invalidation_reason;
};

struct OrderFlowContext {
    double bid_ask_imbalance = 0.0; // [-1.0, +1.0]
    double volume_delta = 0.0;      // Buy volume - Sell volume
    bool available = false;
};

struct StrategyParams {
    int sma_short_period = 10;
    int sma_long_period = 30;
    int rsi_period = 14;
    double rsi_overbought = 70.0;
    double rsi_oversold = 30.0;
    int macd_fast = 12;
    int macd_slow = 26;
    int macd_signal = 9;
    bool allow_short_fade_in_downtrend = true;
    bool allow_macro_accumulation = false;
    std::optional<double> macro_support_level;
    int orb_opening_bars = 3; // e.g., first 3 x 5m bars = 15m ORB
};

struct StrategyEvaluation {
    SignalType signal = SignalType::HOLD;
    std::string reason;
    IndicatorSnapshot latest;
};

} // namespace algo
