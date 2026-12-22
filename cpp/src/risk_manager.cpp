#include "risk_manager.hpp"

#include <algorithm>
#include <cmath>

namespace algo {

RiskManager::RiskManager() {
    wallets_ = {
        {"SCALP_INTRADAY", "Intraday 9/21 EMA Scalp", 30.0, 0.50, 2.0, 3, 0, 3, 0, 0.0, false, ""},
        {"ORB_MOMENTUM", "Opening Range Breakout", 25.0, 0.50, 2.0, 3, 0, 2, 0, 0.0, false, ""},
        {"MEAN_REVERSION", "VWAP Mean Reversion", 25.0, 0.35, 1.5, 3, 0, 3, 0, 0.0, false, ""},
        {"MACRO_RESERVE", "Macro Reserve / Accumulation", 20.0, 0.25, 2.0, 3, 0, 2, 0, 0.0, false, ""}
    };
}

std::vector<SubWallet> RiskManager::list_wallets() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return wallets_;
}

bool RiskManager::upsert_wallet(const SubWallet& wallet) {
    if (wallet.id.empty() || wallet.allocation_pct <= 0.0 || wallet.allocation_pct > 100.0) {
        return false;
    }
    SubWallet sanitized = wallet;
    sanitized.max_risk_per_trade_pct = std::clamp(sanitized.max_risk_per_trade_pct, 0.25, 0.50);
    sanitized.max_daily_loss_pct = std::clamp(sanitized.max_daily_loss_pct, 1.5, 2.0);
    if (sanitized.max_consecutive_losses <= 0) sanitized.max_consecutive_losses = 3;

    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& w : wallets_) {
        if (w.id == sanitized.id) {
            w = sanitized;
            return true;
        }
    }
    wallets_.push_back(sanitized);
    return true;
}

void RiskManager::set_global_kill_switch(bool active) {
    std::lock_guard<std::mutex> lock(mutex_);
    global_kill_switch_ = active;
}

bool RiskManager::is_global_kill_switch_active() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return global_kill_switch_;
}

void RiskManager::set_satellite_cap_pct(double pct) {
    std::lock_guard<std::mutex> lock(mutex_);
    satellite_cap_pct_ = std::clamp(pct, 5.0, 10.0);
}

double RiskManager::satellite_cap_pct() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return satellite_cap_pct_;
}

void RiskManager::record_trade_outcome(const std::string& wallet_id, double pnl_delta, double total_equity) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& w : wallets_) {
        if (w.id == wallet_id) {
            w.daily_realized_pnl += pnl_delta;
            if (pnl_delta < 0.0) {
                w.consecutive_losses += 1;
            } else if (pnl_delta > 0.0) {
                w.consecutive_losses = 0;
            }

            double wallet_cap = std::max(1.0, total_equity * (w.allocation_pct / 100.0));
            double max_loss_usd = wallet_cap * (w.max_daily_loss_pct / 100.0);

            if (w.daily_realized_pnl <= -max_loss_usd) {
                w.halted = true;
                w.halt_reason = "Daily drawdown limit breached (" + std::to_string(w.max_daily_loss_pct) + "%)";
            } else if (w.consecutive_losses >= w.max_consecutive_losses) {
                w.halted = true;
                w.halt_reason = "Circuit breaker: " + std::to_string(w.consecutive_losses) + " consecutive losses";
            }
            break;
        }
    }
}

void RiskManager::reset_session(const std::string& wallet_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& w : wallets_) {
        if (wallet_id.empty() || w.id == wallet_id) {
            w.daily_realized_pnl = 0.0;
            w.consecutive_losses = 0;
            w.halted = false;
            w.halt_reason.clear();
        }
    }
}

void RiskManager::set_open_positions_count(const std::string& wallet_id, int count) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& w : wallets_) {
        if (w.id == wallet_id) {
            w.current_open_positions = std::max(0, count);
            break;
        }
    }
}

void RiskManager::record_open_correlation_risk(const std::string& correlation_group, double risk_pct_of_equity) {
    if (correlation_group.empty()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    open_correlation_risk_pct_[correlation_group] += std::max(0.0, risk_pct_of_equity);
}

double RiskManager::get_correlation_group_risk(const std::string& correlation_group) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = open_correlation_risk_pct_.find(correlation_group);
    return (it != open_correlation_risk_pct_.end()) ? it->second : 0.0;
}

void RiskManager::clear_correlation_risk() {
    std::lock_guard<std::mutex> lock(mutex_);
    open_correlation_risk_pct_.clear();
}

RiskCheckResult RiskManager::validate_and_size(
    const OrderRequest& req,
    double total_equity,
    double reference_price,
    const std::string& correlation_group
) const {
    std::lock_guard<std::mutex> lock(mutex_);
    RiskCheckResult res;

    if (global_kill_switch_) {
        res.rejection_reason = "GLOBAL_KILL_SWITCH_ACTIVE: All outbound orders halted";
        return res;
    }

    if (total_equity <= 0.0) {
        res.rejection_reason = "Account equity must be positive";
        return res;
    }

    std::string target_id = req.sub_wallet_id.empty() ? "SCALP_INTRADAY" : req.sub_wallet_id;
    const SubWallet* wallet = nullptr;
    for (const auto& w : wallets_) {
        if (w.id == target_id) {
            wallet = &w;
            break;
        }
    }
    if (!wallet) {
        res.rejection_reason = "Unknown sub-wallet: " + target_id;
        return res;
    }

    res.wallet_id = wallet->id;

    if (wallet->halted) {
        res.rejection_reason = "Sub-wallet " + wallet->id + " locked: " +
                               (wallet->halt_reason.empty() ? "circuit breaker active" : wallet->halt_reason);
        return res;
    }

    if (wallet->current_open_positions >= wallet->max_open_positions) {
        res.rejection_reason = "Sub-wallet " + wallet->id + " reached max open positions (" +
                               std::to_string(wallet->max_open_positions) + ")";
        return res;
    }

    if (!req.stop_loss || *req.stop_loss <= 0.0) {
        res.rejection_reason = "Hard guardrail: stopLoss is required for every order";
        return res;
    }

    double entry = req.limit_price.value_or(reference_price);
    if (entry <= 0.0) {
        res.rejection_reason = "Reference or limit entry price must be positive";
        return res;
    }

    double stop_dist = std::abs(entry - *req.stop_loss);
    if (stop_dist <= 1e-8) {
        res.rejection_reason = "Stop loss cannot equal entry price";
        return res;
    }

    // Spread & slippage friction filter: reject if cost > 20% of expected target distance
    double friction_cost = std::max(0.0, req.spread) + std::max(0.0, req.estimated_slippage);
    if (friction_cost > 0.0) {
        if (!req.take_profit || *req.take_profit <= 0.0) {
            res.rejection_reason = "Friction filter requires takeProfit when spread/slippage is provided";
            return res;
        }
        double target_dist = std::abs(*req.take_profit - entry);
        if (target_dist <= 1e-8) {
            res.rejection_reason = "Take profit cannot equal entry price";
            return res;
        }
        res.friction_ratio = friction_cost / target_dist;
        if (res.friction_ratio > 0.20) {
            res.rejection_reason = "FRICTION_FILTER_REJECTED: Execution cost exceeds 20% of target distance";
            return res;
        }
    }

    double satellite_equity = total_equity * (satellite_cap_pct_ / 100.0);
    double wallet_capital = satellite_equity * (wallet->allocation_pct / 100.0);
    double max_loss_usd = wallet_capital * (wallet->max_daily_loss_pct / 100.0);
    if (wallet->daily_realized_pnl <= -max_loss_usd) {
        res.rejection_reason = "Sub-wallet daily drawdown limit breached";
        return res;
    }

    // Strict 0.25% - 0.5% risk-per-trade sizing from entry-to-stop distance, capped by sub-wallet buying power
    double risk_pct = std::clamp(wallet->max_risk_per_trade_pct, 0.25, 0.50);
    double risk_usd = wallet_capital * (risk_pct / 100.0);
    double max_qty_by_risk = risk_usd / stop_dist;
    double max_qty_by_buying_power = wallet_capital / entry;
    double allowed_qty = std::min(max_qty_by_risk, max_qty_by_buying_power);

    double final_qty = (req.quantity > 0.0) ? std::min(req.quantity, allowed_qty) : allowed_qty;
    if (final_qty <= 0.0) {
        res.rejection_reason = "Computed risk-adjusted quantity is zero";
        return res;
    }

    res.approved = true;
    res.sized_quantity = std::floor(final_qty * 100.0) / 100.0;
    if (res.sized_quantity <= 0.0) res.sized_quantity = final_qty;
    res.risk_amount_usd = res.sized_quantity * stop_dist;

    // Correlation Group Cap: prevent stacking > 1.0% combined risk across correlated symbols
    if (!correlation_group.empty()) {
        double trade_risk_pct = (res.risk_amount_usd / total_equity) * 100.0;
        auto it = open_correlation_risk_pct_.find(correlation_group);
        double existing_pct = (it != open_correlation_risk_pct_.end()) ? it->second : 0.0;
        if (existing_pct + trade_risk_pct > max_correlation_group_risk_pct_ + 1e-9) {
            res.approved = false;
            res.rejection_reason = "CORRELATION_GROUP_CAP_EXCEEDED: Group " + correlation_group +
                                   " would exceed " + std::to_string(max_correlation_group_risk_pct_) + "% cap";
            return res;
        }
    }

    return res;
}

} // namespace algo
