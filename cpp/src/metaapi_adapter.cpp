#include "ibroker.hpp"
#include "http_client.hpp"
#include "json_min.hpp"
#include "mql5_bridge.hpp"

#include <algorithm>
#include <chrono>

namespace algo {

class MetaApiAdapter final : public IBrokerAdapter {
public:
    explicit MetaApiAdapter(BrokerAccount account) : account_(std::move(account)) {
        if (account_.base_url.empty()) {
            account_.base_url = "https://mt-client-api-v1.new-york.agiliumtrade.ai";
        }
    }

    AccountSummary get_account() override {
        AccountSummary out;
        out.provider = provider_to_string(account_.provider);
        out.is_live = account_.is_live;

        if (account_.api_key.empty() || account_.account_id.empty()) {
            out.error = "Missing MetaApi auth token or accountId";
            return out;
        }

        std::string url = base_account_url() + "/account-information";
        auto resp = HttpClient::request("GET", url, auth_headers());
        if (!resp.error.empty()) {
            out.error = resp.error;
            return out;
        }
        if (!resp.ok()) {
            out.error = "MetaApi HTTP " + std::to_string(resp.status_code) + ": " + resp.body;
            return out;
        }

        try {
            auto j = json::parse(resp.body);
            out.connected = true;
            out.account_number = j.get("login").as_string(account_.account_id);
            out.currency = j.get("currency").as_string("USD");
            out.status = j.get("tradeAllowed").as_bool(true) ? "ACTIVE" : "READ_ONLY";
            out.cash = j.get("balance").as_number();
            out.equity = j.get("equity").as_number();
            out.buying_power = j.get("freeMargin").as_number();
            out.margin_used = j.get("margin").as_number();
        } catch (const std::exception& e) {
            out.error = std::string("JSON parse error: ") + e.what();
        }
        return out;
    }

    std::vector<Position> get_positions() override {
        std::vector<Position> positions;
        auto resp = HttpClient::request("GET", base_account_url() + "/positions", auth_headers());
        if (!resp.ok()) return positions;

        try {
            auto j = json::parse(resp.body);
            for (const auto& item : j.as_array()) {
                Position p;
                p.ticker = item.get("symbol").as_string();
                std::string type = item.get("type").as_string();
                p.side = (type.find("SELL") != std::string::npos) ? "SHORT" : "LONG";
                p.quantity = item.get("volume").as_number();
                p.average_price = item.get("openPrice").as_number();
                p.current_price = item.get("currentPrice").as_number();
                p.unrealized_pnl = item.get("profit").as_number();
                p.market_value = p.quantity * p.current_price;
                positions.push_back(std::move(p));
            }
        } catch (...) {}
        return positions;
    }

    std::vector<OrderResponse> get_orders(int /*limit*/) override {
        std::vector<OrderResponse> orders;
        auto resp = HttpClient::request("GET", base_account_url() + "/orders", auth_headers());
        if (!resp.ok()) return orders;

        try {
            auto j = json::parse(resp.body);
            for (const auto& item : j.as_array()) {
                OrderResponse o;
                o.success = true;
                o.order_id = item.get("id").as_string();
                o.ticker = item.get("symbol").as_string();
                std::string type = item.get("type").as_string();
                o.side = (type.find("SELL") != std::string::npos) ? "SELL" : "BUY";
                o.type = type;
                o.quantity = item.get("volume").as_number();
                o.price = item.get("openPrice").as_number();
                std::string state = item.get("state").as_string("new");
                o.lifecycle_status = order_status_from_string(state);
                o.status = order_status_to_string(o.lifecycle_status);
                o.created_at = item.get("time").as_string();
                orders.push_back(std::move(o));
            }
        } catch (...) {}
        return orders;
    }

    OrderResponse place_order(const OrderRequest& req) override {
        OrderResponse out;
        out.ticker = req.ticker;
        out.side = req.side;
        out.type = req.type;
        out.quantity = req.quantity;
        out.lifecycle_status = OrderLifecycleStatus::REJECTED;
        out.status = "rejected";

        std::string side_upper = req.side;
        std::transform(side_upper.begin(), side_upper.end(), side_upper.begin(), ::toupper);
        std::string type_upper = req.type;
        std::transform(type_upper.begin(), type_upper.end(), type_upper.begin(), ::toupper);

        std::string action_type;
        if (type_upper == "LIMIT") {
            action_type = (side_upper == "SELL") ? "ORDER_TYPE_SELL_LIMIT" : "ORDER_TYPE_BUY_LIMIT";
        } else {
            action_type = (side_upper == "SELL") ? "ORDER_TYPE_SELL" : "ORDER_TYPE_BUY";
        }

        json::Value payload(json::Object{});
        payload["actionType"] = action_type;
        payload["symbol"] = req.ticker;
        payload["volume"] = req.quantity;
        if (type_upper == "LIMIT" && req.limit_price) {
            payload["openPrice"] = *req.limit_price;
        }
        if (req.stop_loss) payload["stopLoss"] = *req.stop_loss;
        if (req.take_profit) payload["takeProfit"] = *req.take_profit;
        if (!req.comment.empty()) payload["comment"] = req.comment;

        auto headers = auth_headers();
        headers["Content-Type"] = "application/json";

        auto t0 = std::chrono::steady_clock::now();
        auto resp = HttpClient::request("POST", base_account_url() + "/trade", headers, payload.dump());
        auto t1 = std::chrono::steady_clock::now();
        out.latency_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();

        if (!resp.error.empty()) {
            out.error = resp.error;
            return out;
        }
        if (!resp.ok()) {
            out.error = "MetaApi trade rejected (" + std::to_string(resp.status_code) + "): " + resp.body;
            return out;
        }

        try {
            auto j = json::parse(resp.body);
            std::string retcode = j.get("stringCode").as_string();
            out.success = (retcode == "TRADE_RETCODE_DONE" || retcode == "TRADE_RETCODE_PLACED");
            out.order_id = j.get("orderId").as_string(j.get("positionId").as_string());
            if (retcode == "TRADE_RETCODE_DONE") {
                out.lifecycle_status = OrderLifecycleStatus::FILLED;
                out.filled_qty = req.quantity;
            } else if (retcode == "TRADE_RETCODE_PLACED") {
                out.lifecycle_status = OrderLifecycleStatus::ACCEPTED;
                out.filled_qty = 0.0;
            } else {
                out.lifecycle_status = OrderLifecycleStatus::REJECTED;
                out.error = j.get("message").as_string(retcode);
            }
            out.status = order_status_to_string(out.lifecycle_status);
        } catch (const std::exception& e) {
            out.success = false;
            out.error = std::string("JSON parse error: ") + e.what();
        }
        return out;
    }

    bool close_position(const std::string& symbol, std::string& error_out) override {
        json::Value payload(json::Object{});
        payload["actionType"] = "POSITION_CLOSE_SYMBOL";
        payload["symbol"] = symbol;

        auto headers = auth_headers();
        headers["Content-Type"] = "application/json";
        auto resp = HttpClient::request("POST", base_account_url() + "/trade", headers, payload.dump());
        if (!resp.ok()) {
            error_out = resp.error.empty() ? resp.body : resp.error;
            return false;
        }
        return true;
    }

private:
    BrokerAccount account_;

    std::string base_account_url() const {
        return account_.base_url + "/users/current/accounts/" + account_.account_id;
    }

    std::map<std::string, std::string> auth_headers() const {
        return {
            {"auth-token", account_.api_key}
        };
    }
};

// Extensibility stub for future CCXT / MQL5 EA Bridge adapters
class UnimplementedHookAdapter final : public IBrokerAdapter {
public:
    explicit UnimplementedHookAdapter(BrokerProvider p) : provider_(p) {}
    AccountSummary get_account() override {
        AccountSummary s;
        s.provider = provider_to_string(provider_);
        s.error = s.provider + " adapter slot is registered for future implementation";
        return s;
    }
    std::vector<Position> get_positions() override { return {}; }
    std::vector<OrderResponse> get_orders(int) override { return {}; }
    OrderResponse place_order(const OrderRequest& req) override {
        OrderResponse o;
        o.ticker = req.ticker;
        o.lifecycle_status = OrderLifecycleStatus::REJECTED;
        o.status = "rejected";
        o.error = provider_to_string(provider_) + " adapter not yet implemented";
        return o;
    }
    bool close_position(const std::string&, std::string& err) override {
        err = provider_to_string(provider_) + " adapter not yet implemented";
        return false;
    }
private:
    BrokerProvider provider_;
};

std::unique_ptr<IBrokerAdapter> create_alpaca_adapter(const BrokerAccount& account);

std::unique_ptr<IBrokerAdapter> create_broker_adapter(const BrokerAccount& account) {
    switch (account.provider) {
        case BrokerProvider::ALPACA_PAPER:
        case BrokerProvider::ALPACA_LIVE:
            return create_alpaca_adapter(account);
        case BrokerProvider::METAAPI_MT4:
        case BrokerProvider::METAAPI_MT5:
            return std::make_unique<MetaApiAdapter>(account);
        case BrokerProvider::CCXT_HOOK:
            return std::make_unique<UnimplementedHookAdapter>(account.provider);
        case BrokerProvider::MQL5_EA_BRIDGE_HOOK:
            return create_mql5_bridge_adapter(account);
    }
    return create_alpaca_adapter(account);
}

} // namespace algo
