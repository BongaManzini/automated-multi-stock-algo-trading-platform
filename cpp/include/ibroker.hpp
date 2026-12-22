#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace algo {

enum class BrokerProvider {
    ALPACA_PAPER,
    ALPACA_LIVE,
    METAAPI_MT4,
    METAAPI_MT5,
    CCXT_HOOK,
    MQL5_EA_BRIDGE_HOOK
};

inline std::string provider_to_string(BrokerProvider p) {
    switch (p) {
        case BrokerProvider::ALPACA_PAPER: return "ALPACA_PAPER";
        case BrokerProvider::ALPACA_LIVE: return "ALPACA_LIVE";
        case BrokerProvider::METAAPI_MT4: return "METAAPI_MT4";
        case BrokerProvider::METAAPI_MT5: return "METAAPI_MT5";
        case BrokerProvider::CCXT_HOOK: return "CCXT_HOOK";
        case BrokerProvider::MQL5_EA_BRIDGE_HOOK: return "MQL5_EA_BRIDGE_HOOK";
    }
    return "ALPACA_PAPER";
}

inline BrokerProvider provider_from_string(const std::string& s, bool is_live = false) {
    if (s == "ALPACA_LIVE") return BrokerProvider::ALPACA_LIVE;
    if (s == "ALPACA_PAPER" || s == "alpaca") {
        return is_live ? BrokerProvider::ALPACA_LIVE : BrokerProvider::ALPACA_PAPER;
    }
    if (s == "METAAPI_MT4" || s == "mt4") return BrokerProvider::METAAPI_MT4;
    if (s == "METAAPI_MT5" || s == "metaapi" || s == "metatrader" || s == "mt5") {
        return BrokerProvider::METAAPI_MT5;
    }
    if (s == "CCXT_HOOK" || s == "ccxt") return BrokerProvider::CCXT_HOOK;
    if (s == "MQL5_EA_BRIDGE_HOOK" || s == "mql5_bridge") return BrokerProvider::MQL5_EA_BRIDGE_HOOK;
    return is_live ? BrokerProvider::ALPACA_LIVE : BrokerProvider::ALPACA_PAPER;
}

enum class OrderLifecycleStatus {
    NEW,
    ACCEPTED,
    PARTIALLY_FILLED,
    FILLED,
    CANCELED,
    REJECTED
};

inline std::string order_status_to_string(OrderLifecycleStatus s) {
    switch (s) {
        case OrderLifecycleStatus::NEW: return "new";
        case OrderLifecycleStatus::ACCEPTED: return "accepted";
        case OrderLifecycleStatus::PARTIALLY_FILLED: return "partially_filled";
        case OrderLifecycleStatus::FILLED: return "filled";
        case OrderLifecycleStatus::CANCELED: return "canceled";
        case OrderLifecycleStatus::REJECTED: return "rejected";
    }
    return "new";
}

inline OrderLifecycleStatus order_status_from_string(const std::string& s) {
    if (s == "filled" || s == "FILLED" || s == "TRADE_RETCODE_DONE") return OrderLifecycleStatus::FILLED;
    if (s == "partially_filled" || s == "PARTIALLY_FILLED") return OrderLifecycleStatus::PARTIALLY_FILLED;
    if (s == "accepted" || s == "ACCEPTED" || s == "pending_new") return OrderLifecycleStatus::ACCEPTED;
    if (s == "canceled" || s == "CANCELED" || s == "cancelled") return OrderLifecycleStatus::CANCELED;
    if (s == "rejected" || s == "REJECTED") return OrderLifecycleStatus::REJECTED;
    return OrderLifecycleStatus::NEW;
}

struct BrokerAccount {
    std::string id;
    std::string label;
    BrokerProvider provider = BrokerProvider::ALPACA_PAPER;
    bool is_live = false;
    std::string api_key;      // Alpaca Key ID OR MetaApi Auth Token
    std::string api_secret;   // Alpaca Secret Key
    std::string account_id;   // MetaApi Account ID
    std::string base_url;     // Optional custom override URL
};

struct AccountSummary {
    bool connected = false;
    std::string provider;
    std::string account_number;
    std::string currency = "USD";
    std::string status;
    double cash = 0.0;
    double equity = 0.0;
    double buying_power = 0.0;
    double margin_used = 0.0;
    bool is_live = false;
    std::string error;
};

struct Position {
    std::string ticker;
    std::string side = "LONG";
    double quantity = 0.0;
    double average_price = 0.0;
    double current_price = 0.0;
    double unrealized_pnl = 0.0;
    double market_value = 0.0;
};

struct OrderRequest {
    std::string ticker;
    std::string side;       // "BUY" or "SELL"
    std::string type;       // "MARKET" or "LIMIT"
    double quantity = 0.0;
    std::optional<double> limit_price;
    std::optional<double> stop_loss;
    std::optional<double> take_profit;
    double spread = 0.0;
    double estimated_slippage = 0.0;
    std::string sub_wallet_id;
    std::string comment;
};

struct OrderResponse {
    bool success = false;
    std::string order_id;
    std::string ticker;
    std::string side;
    std::string type;
    double quantity = 0.0;
    double filled_qty = 0.0;
    double price = 0.0;
    OrderLifecycleStatus lifecycle_status = OrderLifecycleStatus::NEW;
    std::string status = "new";
    std::string created_at;
    long long latency_ms = 0;
    std::string error;
};

class IBrokerAdapter {
public:
    virtual ~IBrokerAdapter() = default;
    virtual AccountSummary get_account() = 0;
    virtual std::vector<Position> get_positions() = 0;
    virtual std::vector<OrderResponse> get_orders(int limit = 50) = 0;
    virtual OrderResponse place_order(const OrderRequest& req) = 0;
    virtual bool close_position(const std::string& symbol, std::string& error_out) = 0;
};

std::unique_ptr<IBrokerAdapter> create_broker_adapter(const BrokerAccount& account);

} // namespace algo
