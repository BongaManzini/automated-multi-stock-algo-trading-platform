#pragma once

#include "ibroker.hpp"
#include "models.hpp"
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace algo {

struct SubWallet {
    std::string id;
    std::string name;
    double allocation_pct = 25.0;        // % of total account equity
    double max_risk_per_trade_pct = 0.5; // 0.25% - 0.5% risk-per-trade
    double max_daily_loss_pct = 2.0;     // 1.5% - 2.0% hard daily drawdown halt
    int max_consecutive_losses = 3;      // 3 consecutive losses circuit breaker
    int consecutive_losses = 0;
    int max_open_positions = 3;
    int current_open_positions = 0;
    double daily_realized_pnl = 0.0;
    bool halted = false;
    std::string halt_reason;
};

struct RiskCheckResult {
    bool approved = false;
    double sized_quantity = 0.0;
    double risk_amount_usd = 0.0;
    double friction_ratio = 0.0;
    std::string wallet_id;
    std::string rejection_reason;
};

class RiskManager {
public:
    RiskManager();

    std::vector<SubWallet> list_wallets() const;
    bool upsert_wallet(const SubWallet& wallet);
    void set_global_kill_switch(bool active);
    bool is_global_kill_switch_active() const;

    void set_satellite_cap_pct(double pct);
    double satellite_cap_pct() const;

    void record_trade_outcome(const std::string& wallet_id, double pnl_delta, double total_equity);
    void reset_session(const std::string& wallet_id = "");
    void set_open_positions_count(const std::string& wallet_id, int count);

    void record_open_correlation_risk(const std::string& correlation_group, double risk_pct_of_equity);
    double get_correlation_group_risk(const std::string& correlation_group) const;
    void clear_correlation_risk();

    // Deterministic, non-overrideable pre-trade gate
    RiskCheckResult validate_and_size(
        const OrderRequest& req,
        double total_equity,
        double reference_price,
        const std::string& correlation_group = ""
    ) const;

private:
    mutable std::mutex mutex_;
    std::vector<SubWallet> wallets_;
    std::map<std::string, double> open_correlation_risk_pct_;
    double max_correlation_group_risk_pct_ = 1.0; // Hard 1.0% combined simultaneous risk cap
    bool global_kill_switch_ = false;
    double satellite_cap_pct_ = 10.0; // Core-Satellite hard cap (5% - 10% Funny Money)
};

} // namespace algo
