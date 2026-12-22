#include "mql5_bridge.hpp"
#include <algorithm>

namespace algo {

Mql5BridgeState& Mql5BridgeState::instance() {
    static Mql5BridgeState inst;
    return inst;
}

void Mql5BridgeState::update_snapshot(
    const AccountSummary& account,
    const std::vector<Position>& positions,
    const std::string& symbol,
    const std::string& timeframe,
    const std::vector<OHLCV>& candles
) {
    std::lock_guard<std::mutex> lock(mutex_);
    account_ = account;
    account_.provider = "MQL5_EA_BRIDGE_HOOK";
    account_.connected = true;
    positions_ = positions;

    if (!symbol.empty() && !candles.empty()) {
        candle_cache_[symbol + ":" + timeframe] = candles;
    }
}

void Mql5BridgeState::acknowledge_command(const OrderResponse& ack) {
    std::lock_guard<std::mutex> lock(mutex_);
    bool updated = false;
    for (auto& existing : order_history_) {
        if (existing.order_id == ack.order_id) {
            existing = ack;
            updated = true;
            break;
        }
    }
    if (!updated) {
        order_history_.insert(order_history_.begin(), ack);
        if (order_history_.size() > 100) order_history_.pop_back();
    }
}

std::vector<BridgeCommand> Mql5BridgeState::pop_pending_commands() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<BridgeCommand> out = std::move(pending_commands_);
    pending_commands_.clear();
    return out;
}

AccountSummary Mql5BridgeState::get_account() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!account_.connected) {
        AccountSummary s;
        s.provider = "MQL5_EA_BRIDGE_HOOK";
        s.connected = false;
        s.error = "Waiting for MT5 EA heartbeat on POST /mt5/bridge/sync";
        return s;
    }
    return account_;
}

std::vector<Position> Mql5BridgeState::get_positions() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return positions_;
}

std::vector<OrderResponse> Mql5BridgeState::get_orders(int limit) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (static_cast<int>(order_history_.size()) <= limit) return order_history_;
    return std::vector<OrderResponse>(order_history_.begin(), order_history_.begin() + limit);
}

std::vector<OHLCV> Mql5BridgeState::get_candles(const std::string& symbol, const std::string& timeframe) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = candle_cache_.find(symbol + ":" + timeframe);
    if (it != candle_cache_.end()) return it->second;
    return {};
}

std::string Mql5BridgeState::enqueue_order(const OrderRequest& req) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string id = "mt5_cmd_" + std::to_string(++seq_);

    BridgeCommand cmd;
    cmd.command_id = id;
    cmd.action = "ORDER";
    cmd.order = req;
    pending_commands_.push_back(std::move(cmd));

    OrderResponse pending;
    pending.success = true;
    pending.order_id = id;
    pending.ticker = req.ticker;
    pending.side = req.side;
    pending.type = req.type;
    pending.quantity = req.quantity;
    pending.filled_qty = 0.0;
    pending.price = req.limit_price.value_or(0.0);
    pending.lifecycle_status = OrderLifecycleStatus::NEW;
    pending.status = "new";
    order_history_.insert(order_history_.begin(), std::move(pending));
    if (order_history_.size() > 100) order_history_.pop_back();
    return id;
}

std::string Mql5BridgeState::enqueue_close(const std::string& symbol) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string id = "mt5_close_" + std::to_string(++seq_);
    BridgeCommand cmd;
    cmd.command_id = id;
    cmd.action = "CLOSE_SYMBOL";
    cmd.order.ticker = symbol;
    pending_commands_.push_back(std::move(cmd));
    return id;
}

void Mql5BridgeState::clear_for_test() {
    std::lock_guard<std::mutex> lock(mutex_);
    account_ = AccountSummary{};
    positions_.clear();
    pending_commands_.clear();
    order_history_.clear();
    candle_cache_.clear();
    seq_ = 0;
}

class Mql5BridgeAdapter final : public IBrokerAdapter {
public:
    explicit Mql5BridgeAdapter(BrokerAccount account) : account_(std::move(account)) {}

    AccountSummary get_account() override {
        auto s = Mql5BridgeState::instance().get_account();
        s.is_live = account_.is_live;
        return s;
    }

    std::vector<Position> get_positions() override {
        return Mql5BridgeState::instance().get_positions();
    }

    std::vector<OrderResponse> get_orders(int limit) override {
        return Mql5BridgeState::instance().get_orders(limit);
    }

    OrderResponse place_order(const OrderRequest& req) override {
        std::string id = Mql5BridgeState::instance().enqueue_order(req);
        OrderResponse out;
        out.success = true;
        out.order_id = id;
        out.ticker = req.ticker;
        out.side = req.side;
        out.type = req.type;
        out.quantity = req.quantity;
        out.filled_qty = 0.0;
        out.lifecycle_status = OrderLifecycleStatus::NEW;
        out.status = "new"; // Never optimistically FILLED until MT5 EA acks
        return out;
    }

    bool close_position(const std::string& symbol, std::string& /*error_out*/) override {
        Mql5BridgeState::instance().enqueue_close(symbol);
        return true;
    }

private:
    BrokerAccount account_;
};

std::unique_ptr<IBrokerAdapter> create_mql5_bridge_adapter(const BrokerAccount& account) {
    return std::make_unique<Mql5BridgeAdapter>(account);
}

} // namespace algo
