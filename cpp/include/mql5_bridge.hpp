#pragma once

#include "ibroker.hpp"
#include "models.hpp"
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace algo {

struct BridgeCommand {
    std::string command_id;
    std::string action; // "ORDER" or "CLOSE_SYMBOL"
    OrderRequest order;
};

class Mql5BridgeState {
public:
    static Mql5BridgeState& instance();

    // Called by MT5 EA via POST /mt5/bridge/sync
    void update_snapshot(
        const AccountSummary& account,
        const std::vector<Position>& positions,
        const std::string& symbol,
        const std::string& timeframe,
        const std::vector<OHLCV>& candles
    );

    void acknowledge_command(const OrderResponse& ack);

    // Called by MT5 EA via GET /mt5/bridge/poll
    std::vector<BridgeCommand> pop_pending_commands();

    // Called by Mql5BridgeAdapter & MarketDataFetcher
    AccountSummary get_account() const;
    std::vector<Position> get_positions() const;
    std::vector<OrderResponse> get_orders(int limit = 50) const;
    std::vector<OHLCV> get_candles(const std::string& symbol, const std::string& timeframe) const;

    std::string enqueue_order(const OrderRequest& req);
    std::string enqueue_close(const std::string& symbol);
    void clear_for_test();

private:
    Mql5BridgeState() = default;
    mutable std::mutex mutex_;
    AccountSummary account_;
    std::vector<Position> positions_;
    std::vector<BridgeCommand> pending_commands_;
    std::vector<OrderResponse> order_history_;
    std::map<std::string, std::vector<OHLCV>> candle_cache_;
    long long seq_ = 0;
};

std::unique_ptr<IBrokerAdapter> create_mql5_bridge_adapter(const BrokerAccount& account);

} // namespace algo
