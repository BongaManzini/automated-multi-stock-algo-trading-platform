#pragma once

#include "account_manager.hpp"
#include "models.hpp"
#include "risk_manager.hpp"
#include "telemetry_ledger.hpp"
#include "universe.hpp"

#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace algo {

struct ScannerResult {
    std::string symbol;
    std::string asset_class = "EQUITY";
    std::string correlation_group = "US_TECH_BETA";
    int tier = 2;
    std::string regime;
    std::string strategy_id;
    std::string side;
    double entry_price = 0.0;
    double stop_loss = 0.0;
    double take_profit = 0.0;
    double confidence_score = 0.0;
    double relative_strength = 0.0;
    double wfo_expectancy = 0.0;
    double wfo_sharpe = 0.0;
    bool wfo_passed = false;
    bool risk_approved = false;
    double sized_quantity = 0.0;
    double composite_score = 0.0;
    std::string status_note;
};

class TopChartsScanner {
public:
    TopChartsScanner(AccountManager& accounts, RiskManager& risk, TelemetryLedger& ledger, MarketUniverse& universe);
    ~TopChartsScanner();

    void start(int interval_seconds = 60);
    void stop();

    void set_watchlist(std::vector<std::string> symbols);
    std::vector<std::string> get_watchlist() const;

    std::vector<ScannerResult> scan_now(std::string& error_out, bool force_all_tiers = true);
    std::vector<ScannerResult> cached_results() const;
    std::map<std::string, std::string> benchmark_regimes() const;
    std::string last_scan_utc() const;

    static double compute_relative_strength(
        const std::vector<OHLCV>& asset_candles,
        const std::vector<OHLCV>& benchmark_candles
    );

    static ScannerResult score_symbol(
        const std::string& symbol,
        const std::vector<OHLCV>& htf_candles,
        const std::vector<OHLCV>& ltf_candles,
        const RiskManager& risk,
        double equity,
        const std::vector<OHLCV>& benchmark_candles = {}
    );

private:
    AccountManager& accounts_;
    RiskManager& risk_;
    TelemetryLedger& ledger_;
    MarketUniverse& universe_;

    mutable std::mutex mutex_;
    std::vector<ScannerResult> cached_;
    std::map<std::string, std::string> benchmark_regimes_;
    std::string last_scan_utc_;
    int tick_count_ = 0;

    std::atomic<bool> running_{false};
    std::thread worker_;
};

} // namespace algo
