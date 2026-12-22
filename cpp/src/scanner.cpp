#include "scanner.hpp"
#include "data_hygiene.hpp"
#include "market_data.hpp"
#include "strategy_engine.hpp"
#include "validation_engine.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace algo {

namespace {

std::string now_utc_iso() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm_utc{};
    gmtime_r(&t, &tm_utc);
    std::ostringstream oss;
    oss << std::put_time(&tm_utc, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

std::string map_strategy_to_wallet(const std::string& strategy_id) {
    if (strategy_id.find("ORB") != std::string::npos) return "ORB_MOMENTUM";
    if (strategy_id.find("VWAP") != std::string::npos) return "MEAN_REVERSION";
    if (strategy_id.find("MACRO") != std::string::npos) return "MACRO_RESERVE";
    return "SCALP_INTRADAY";
}

bool is_provider_compatible(BrokerProvider active_provider, BrokerProvider preferred) {
    bool active_is_alpaca = (active_provider == BrokerProvider::ALPACA_PAPER || active_provider == BrokerProvider::ALPACA_LIVE);
    bool pref_is_alpaca = (preferred == BrokerProvider::ALPACA_PAPER || preferred == BrokerProvider::ALPACA_LIVE);
    return active_is_alpaca == pref_is_alpaca;
}

} // namespace

TopChartsScanner::TopChartsScanner(AccountManager& accounts, RiskManager& risk, TelemetryLedger& ledger, MarketUniverse& universe)
    : accounts_(accounts), risk_(risk), ledger_(ledger), universe_(universe) {}

TopChartsScanner::~TopChartsScanner() {
    stop();
}

void TopChartsScanner::start(int interval_seconds) {
    if (running_) return;
    running_ = true;
    worker_ = std::thread([this, interval_seconds]() {
        while (running_) {
            std::string err;
            scan_now(err, false); // Tiered scheduling on background loop
            for (int s = 0; s < interval_seconds && running_; ++s) {
                std::this_thread::sleep_for(std::chrono::seconds(1));
            }
        }
    });
}

void TopChartsScanner::stop() {
    running_ = false;
    if (worker_.joinable()) {
        worker_.join();
    }
}

void TopChartsScanner::set_watchlist(std::vector<std::string> symbols) {
    for (const auto& sym : symbols) {
        if (!universe_.find(sym)) {
            auto entry = MarketUniverse::classify_symbol(sym);
            entry.enabled = true;
            universe_.upsert_symbol(entry);
        } else {
            universe_.toggle_symbol(sym, true);
        }
    }
}

std::vector<std::string> TopChartsScanner::get_watchlist() const {
    std::vector<std::string> syms;
    for (const auto& u : universe_.list_enabled()) {
        syms.push_back(u.symbol);
    }
    return syms;
}

std::vector<ScannerResult> TopChartsScanner::cached_results() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cached_;
}

std::map<std::string, std::string> TopChartsScanner::benchmark_regimes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return benchmark_regimes_;
}

std::string TopChartsScanner::last_scan_utc() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_scan_utc_;
}

double TopChartsScanner::compute_relative_strength(
    const std::vector<OHLCV>& asset_candles,
    const std::vector<OHLCV>& benchmark_candles
) {
    if (asset_candles.size() < 2 || benchmark_candles.size() < 2) return 0.0;
    size_t lookback = std::min<size_t>({20, asset_candles.size() - 1, benchmark_candles.size() - 1});
    double a_start = asset_candles[asset_candles.size() - 1 - lookback].close;
    double a_end = asset_candles.back().close;
    double b_start = benchmark_candles[benchmark_candles.size() - 1 - lookback].close;
    double b_end = benchmark_candles.back().close;
    if (a_start <= 0.0 || b_start <= 0.0) return 0.0;
    double a_ret = ((a_end - a_start) / a_start) * 100.0;
    double b_ret = ((b_end - b_start) / b_start) * 100.0;
    return a_ret - b_ret; // Positive = outperforming benchmark
}

ScannerResult TopChartsScanner::score_symbol(
    const std::string& symbol,
    const std::vector<OHLCV>& htf_candles,
    const std::vector<OHLCV>& ltf_candles,
    const RiskManager& risk,
    double equity,
    const std::vector<OHLCV>& benchmark_candles
) {
    auto meta = MarketUniverse::classify_symbol(symbol);
    ScannerResult out;
    out.symbol = symbol;
    out.asset_class = asset_class_to_string(meta.asset_class);
    out.correlation_group = meta.correlation_group;
    out.tier = static_cast<int>(meta.tier);

    if (ltf_candles.size() < 25) {
        out.status_note = "Insufficient candle history";
        return out;
    }

    StrategyParams params;
    MarketRegime regime = RegimeClassifier::classify(htf_candles.empty() ? ltf_candles : htf_candles);
    auto signals = StrategyMatrix::evaluate_all(symbol, htf_candles, ltf_candles, params);
    auto best = StrategyMatrix::select_best_signal(signals);
    auto wfo = ValidationEngine::run_walk_forward(ltf_candles, params, 4);

    out.regime = regime_to_string(regime);
    out.strategy_id = best.strategy_id;
    out.side = signal_to_string(best.side);
    out.entry_price = best.entry_price;
    out.stop_loss = best.stop_loss;
    out.take_profit = best.take_profit;
    out.confidence_score = best.confidence_score;
    out.relative_strength = compute_relative_strength(
        htf_candles.empty() ? ltf_candles : htf_candles,
        benchmark_candles
    );
    out.wfo_expectancy = wfo.avg_oos_expectancy;
    out.wfo_sharpe = wfo.avg_oos_sharpe;
    out.wfo_passed = wfo.passed_wfo;

    double score = 0.0;
    if (best.side != SignalType::HOLD) {
        score += best.confidence_score * 40.0;

        OrderRequest req;
        req.ticker = symbol;
        req.side = out.side;
        req.type = "MARKET";
        req.sub_wallet_id = map_strategy_to_wallet(best.strategy_id);
        req.stop_loss = best.stop_loss;
        req.take_profit = best.take_profit;

        auto check = risk.validate_and_size(req, equity, best.entry_price, meta.correlation_group);
        out.risk_approved = check.approved;
        out.sized_quantity = DataHygiene::normalize_quantity(check.sized_quantity, meta.preferred_provider);
        if (check.approved) {
            score += 20.0;
            out.status_note = "Risk & friction approved";
        } else {
            out.status_note = check.rejection_reason;
        }
    } else {
        out.status_note = best.invalidation_reason;
    }

    if (out.relative_strength > 0.0) {
        score += std::min(10.0, out.relative_strength * 2.0);
    }

    if (wfo.passed_wfo) {
        score += 20.0 + std::min(10.0, std::max(0.0, wfo.avg_oos_sharpe * 3.0));
    } else if (wfo.avg_oos_expectancy > 0.0) {
        score += 10.0;
    }

    out.composite_score = std::clamp(score, 0.0, 100.0);
    return out;
}

std::vector<ScannerResult> TopChartsScanner::scan_now(std::string& error_out, bool force_all_tiers) {
    error_out.clear();
    auto active = accounts_.get_active_account();
    if (!active) {
        error_out = "No active broker account configured";
        return {};
    }

    auto adapter = create_broker_adapter(*active);
    auto summary = adapter->get_account();
    double equity = summary.connected ? summary.equity : 0.0;
    if (!summary.connected) {
        error_out = summary.error.empty() ? "Active broker account not connected" : summary.error;
        return {};
    }

    int current_tick = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        tick_count_ = (tick_count_ + 1) % 15;
        current_tick = tick_count_;
    }

    auto due_symbols = force_all_tiers ? universe_.list_enabled() : universe_.get_due_symbols(current_tick);

    // Fetch benchmark HTF series for RS & Global Market Regime Header Bar
    std::map<std::string, std::vector<OHLCV>> bench_cache;
    std::map<std::string, std::string> new_regimes;
    for (const auto& bench : {"QQQ", "SPY", "XAUUSD", "BTC/USD", "EURUSD"}) {
        auto info = MarketUniverse::classify_symbol(bench);
        if (!is_provider_compatible(active->provider, info.preferred_provider)) continue;
        std::string b_err;
        auto b_bars = MarketDataFetcher::fetch_candles(*active, bench, "1h", 120, b_err);
        if (!b_bars.empty()) {
            new_regimes[bench] = regime_to_string(RegimeClassifier::classify(b_bars));
            bench_cache[bench] = std::move(b_bars);
        }
    }

    std::vector<ScannerResult> results;
    for (const auto& entry : due_symbols) {
        if (!is_provider_compatible(active->provider, entry.preferred_provider)) {
            continue;
        }
        std::string htf_err, ltf_err;
        auto htf = MarketDataFetcher::fetch_candles(*active, entry.symbol, "1h", 120, htf_err);
        auto ltf = MarketDataFetcher::fetch_candles(*active, entry.symbol, "5m", 120, ltf_err);
        if (ltf.empty()) {
            ScannerResult r;
            r.symbol = entry.symbol;
            r.asset_class = asset_class_to_string(entry.asset_class);
            r.correlation_group = entry.correlation_group;
            r.tier = static_cast<int>(entry.tier);
            r.status_note = ltf_err.empty() ? "No bars returned" : ltf_err;
            results.push_back(std::move(r));
            continue;
        }

        const auto& bench_bars = bench_cache.count(entry.benchmark_symbol)
            ? bench_cache[entry.benchmark_symbol]
            : std::vector<OHLCV>{};

        auto scored = score_symbol(entry.symbol, htf, ltf, risk_, equity, bench_bars);
        if (scored.side != "HOLD" && scored.risk_approved) {
            ledger_.record({"", "SCANNER_SIGNAL", entry.symbol, map_strategy_to_wallet(scored.strategy_id),
                            scored.side, scored.sized_quantity, 0.0,
                            "Score=" + std::to_string(static_cast<int>(scored.composite_score))});
        }
        results.push_back(std::move(scored));
    }

    std::sort(results.begin(), results.end(), [](const ScannerResult& a, const ScannerResult& b) {
        return a.composite_score > b.composite_score;
    });

    {
        std::lock_guard<std::mutex> lock(mutex_);
        cached_ = results;
        for (const auto& [k, v] : new_regimes) benchmark_regimes_[k] = v;
        last_scan_utc_ = now_utc_iso();
    }
    return results;
}

} // namespace algo
