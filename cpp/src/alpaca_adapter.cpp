#include "ibroker.hpp"
#include "http_client.hpp"
#include "json_min.hpp"

#include <algorithm>
#include <chrono>

namespace algo {

namespace {

std::string normalize_alpaca_symbol(std::string sym) {
    std::transform(sym.begin(), sym.end(), sym.begin(), ::toupper);
    if (sym == "BTC_USD") return "BTC/USD";
    if (sym == "ETH_USD") return "ETH/USD";
    return sym;
}

bool is_crypto_symbol(const std::string& sym) {
    return sym.find('/') != std::string::npos ||
           sym.find("BTC") != std::string::npos ||
           sym.find("ETH") != std::string::npos;
}

} // namespace

class AlpacaAdapter final : public IBrokerAdapter {
public:
    explicit AlpacaAdapter(BrokerAccount account) : account_(std::move(account)) {
        bool live = (account_.provider == BrokerProvider::ALPACA_LIVE) || account_.is_live;
        account_.is_live = live;
        if (account_.base_url.empty()) {
            account_.base_url = live
                ? "https://api.alpaca.markets"
                : "https://paper-api.alpaca.markets";
        }
    }

    AccountSummary get_account() override {
        AccountSummary out;
        out.provider = provider_to_string(account_.provider);
        out.is_live = account_.is_live;

        if (account_.api_key.empty() || account_.api_secret.empty()) {
            out.error = "Missing Alpaca API key or secret";
            return out;
        }

        auto resp = HttpClient::request("GET", account_.base_url + "/v2/account", auth_headers());
        if (!resp.error.empty()) {
            out.error = resp.error;
            return out;
        }
        if (!resp.ok()) {
            out.error = "Alpaca HTTP " + std::to_string(resp.status_code) + ": " + resp.body;
            return out;
        }

        try {
            auto j = json::parse(resp.body);
            out.connected = true;
            out.account_number = j.get("account_number").as_string();
            out.currency = j.get("currency").as_string("USD");
            out.status = j.get("status").as_string();
            out.cash = j.get("cash").as_number();
            out.equity = j.get("equity").as_number();
            out.buying_power = j.get("buying_power").as_number();
            out.margin_used = j.get("initial_margin").as_number();
        } catch (const std::exception& e) {
            out.error = std::string("JSON parse error: ") + e.what();
        }
        return out;
    }

    std::vector<Position> get_positions() override {
        std::vector<Position> positions;
        auto resp = HttpClient::request("GET", account_.base_url + "/v2/positions", auth_headers());
        if (!resp.ok()) return positions;

        try {
            auto j = json::parse(resp.body);
            for (const auto& item : j.as_array()) {
                Position p;
                p.ticker = item.get("symbol").as_string();
                p.quantity = item.get("qty").as_number();
                p.side = item.get("side").as_string("long") == "short" ? "SHORT" : "LONG";
                p.average_price = item.get("avg_entry_price").as_number();
                p.current_price = item.get("current_price").as_number();
                p.unrealized_pnl = item.get("unrealized_pl").as_number();
                p.market_value = item.get("market_value").as_number();
                positions.push_back(std::move(p));
            }
        } catch (...) {}
        return positions;
    }

    std::vector<OrderResponse> get_orders(int limit) override {
        std::vector<OrderResponse> orders;
        auto resp = HttpClient::request(
            "GET",
            account_.base_url + "/v2/orders?status=all&limit=" + std::to_string(limit),
            auth_headers()
        );
        if (!resp.ok()) return orders;

        try {
            auto j = json::parse(resp.body);
            for (const auto& item : j.as_array()) {
                OrderResponse o;
                o.success = true;
                o.order_id = item.get("id").as_string();
                o.ticker = item.get("symbol").as_string();
                o.side = item.get("side").as_string();
                o.type = item.get("type").as_string();
                o.quantity = item.get("qty").as_number();
                o.filled_qty = item.get("filled_qty").as_number();
                o.price = item.get("filled_avg_price").as_number(item.get("limit_price").as_number());
                std::string raw_status = item.get("status").as_string("new");
                o.lifecycle_status = order_status_from_string(raw_status);
                o.status = order_status_to_string(o.lifecycle_status);
                o.created_at = item.get("created_at").as_string();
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

        std::string sym = normalize_alpaca_symbol(req.ticker);
        std::string side_lower = req.side;
        std::transform(side_lower.begin(), side_lower.end(), side_lower.begin(), ::tolower);
        std::string type_lower = req.type.empty() ? "market" : req.type;
        std::transform(type_lower.begin(), type_lower.end(), type_lower.begin(), ::tolower);

        json::Value payload(json::Object{});
        payload["symbol"] = sym;
        payload["qty"] = std::to_string(req.quantity);
        payload["side"] = side_lower;
        payload["type"] = type_lower;
        payload["time_in_force"] = is_crypto_symbol(sym) ? "gtc" : "day";

        if (type_lower == "limit" && req.limit_price) {
            payload["limit_price"] = std::to_string(*req.limit_price);
        }

        // Attach bracket SL/TP when both are provided for equity orders
        if (req.stop_loss && req.take_profit && !is_crypto_symbol(sym)) {
            payload["order_class"] = "bracket";
            json::Value tp(json::Object{});
            tp["limit_price"] = std::to_string(*req.take_profit);
            json::Value sl(json::Object{});
            sl["stop_price"] = std::to_string(*req.stop_loss);
            payload["take_profit"] = tp;
            payload["stop_loss"] = sl;
        }

        auto headers = auth_headers();
        headers["Content-Type"] = "application/json";

        auto t0 = std::chrono::steady_clock::now();
        auto resp = HttpClient::request("POST", account_.base_url + "/v2/orders", headers, payload.dump());
        auto t1 = std::chrono::steady_clock::now();
        out.latency_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();

        if (!resp.error.empty()) {
            out.error = resp.error;
            return out;
        }
        if (!resp.ok()) {
            out.error = "Alpaca order rejected (" + std::to_string(resp.status_code) + "): " + resp.body;
            return out;
        }

        try {
            auto j = json::parse(resp.body);
            out.success = true;
            out.order_id = j.get("id").as_string();
            // Never optimistically mark FILLED before broker confirms
            std::string raw_status = j.get("status").as_string("new");
            out.lifecycle_status = order_status_from_string(raw_status);
            out.status = order_status_to_string(out.lifecycle_status);
            out.filled_qty = j.get("filled_qty").as_number(0.0);
            out.price = j.get("filled_avg_price").as_number(req.limit_price.value_or(0.0));
            out.created_at = j.get("created_at").as_string();
        } catch (const std::exception& e) {
            out.success = false;
            out.error = std::string("JSON parse error: ") + e.what();
        }
        return out;
    }

    bool close_position(const std::string& symbol, std::string& error_out) override {
        std::string sym = normalize_alpaca_symbol(symbol);
        auto resp = HttpClient::request("DELETE", account_.base_url + "/v2/positions/" + sym, auth_headers());
        if (!resp.ok()) {
            error_out = resp.error.empty() ? resp.body : resp.error;
            return false;
        }
        return true;
    }

private:
    BrokerAccount account_;

    std::map<std::string, std::string> auth_headers() const {
        return {
            {"APCA-API-KEY-ID", account_.api_key},
            {"APCA-API-SECRET-KEY", account_.api_secret}
        };
    }
};

std::unique_ptr<IBrokerAdapter> create_alpaca_adapter(const BrokerAccount& account) {
    return std::make_unique<AlpacaAdapter>(account);
}

} // namespace algo
