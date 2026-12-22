#include "http_server.hpp"
#include "data_hygiene.hpp"
#include "ibroker.hpp"
#include "indicators.hpp"
#include "json_min.hpp"
#include "market_data.hpp"
#include "mql5_bridge.hpp"
#include "portfolio_math.hpp"
#include "strategy_engine.hpp"
#include "validation_engine.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <iostream>
#include <sstream>
#include <thread>

namespace algo {

namespace {

std::string mask_secret(const std::string& s) {
    if (s.size() <= 4) return "****";
    return std::string(s.size() - 4, '*') + s.substr(s.size() - 4);
}

json::Value serialize_account(const BrokerAccount& acc) {
    json::Value obj(json::Object{});
    obj["id"] = acc.id;
    obj["label"] = acc.label;
    obj["provider"] = provider_to_string(acc.provider);
    obj["isLive"] = acc.is_live;
    obj["accountId"] = acc.account_id;
    obj["baseUrl"] = acc.base_url;
    obj["apiKeyMasked"] = mask_secret(acc.api_key);
    return obj;
}

json::Value serialize_summary(const AccountSummary& s) {
    json::Value obj(json::Object{});
    obj["connected"] = s.connected;
    obj["provider"] = s.provider;
    obj["accountNumber"] = s.account_number;
    obj["currency"] = s.currency;
    obj["status"] = s.status;
    obj["cash"] = s.cash;
    obj["equity"] = s.equity;
    obj["buyingPower"] = s.buying_power;
    obj["marginUsed"] = s.margin_used;
    obj["isLive"] = s.is_live;
    if (!s.error.empty()) obj["error"] = s.error;
    return obj;
}

json::Value serialize_order(const OrderResponse& o) {
    json::Value obj(json::Object{});
    obj["success"] = o.success;
    obj["orderId"] = o.order_id;
    obj["ticker"] = o.ticker;
    obj["side"] = o.side;
    obj["type"] = o.type;
    obj["quantity"] = o.quantity;
    obj["filledQty"] = o.filled_qty;
    obj["price"] = o.price;
    obj["status"] = o.status;
    obj["createdAt"] = o.created_at;
    obj["latencyMs"] = static_cast<double>(o.latency_ms);
    if (!o.error.empty()) obj["error"] = o.error;
    return obj;
}

json::Value serialize_signal(const Signal& sig) {
    json::Value obj(json::Object{});
    obj["symbol"] = sig.symbol;
    obj["strategyId"] = sig.strategy_id;
    obj["regime"] = regime_to_string(sig.regime);
    obj["side"] = signal_to_string(sig.side);
    obj["entryPrice"] = sig.entry_price;
    obj["stopLoss"] = sig.stop_loss;
    obj["takeProfit"] = sig.take_profit;
    obj["confidenceScore"] = sig.confidence_score;
    obj["invalidationReason"] = sig.invalidation_reason;
    return obj;
}

json::Value serialize_wallet(const SubWallet& w) {
    json::Value obj(json::Object{});
    obj["id"] = w.id;
    obj["name"] = w.name;
    obj["allocationPct"] = w.allocation_pct;
    obj["maxRiskPerTradePct"] = w.max_risk_per_trade_pct;
    obj["maxDailyLossPct"] = w.max_daily_loss_pct;
    obj["maxOpenPositions"] = w.max_open_positions;
    obj["currentOpenPositions"] = w.current_open_positions;
    obj["dailyRealizedPnL"] = w.daily_realized_pnl;
    obj["consecutiveLosses"] = w.consecutive_losses;
    obj["maxConsecutiveLosses"] = w.max_consecutive_losses;
    obj["halted"] = w.halted;
    if (!w.halt_reason.empty()) obj["haltReason"] = w.halt_reason;
    return obj;
}

} // namespace

HttpServer::HttpServer(AccountManager& accounts, RiskManager& risk, TelemetryLedger& ledger, MarketUniverse& universe, TopChartsScanner& scanner, int port)
    : accounts_(accounts), risk_(risk), ledger_(ledger), universe_(universe), scanner_(scanner), port_(port) {}

HttpServer::~HttpServer() {
    stop();
}

bool HttpServer::start() {
    server_fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd_ < 0) return false;

    int opt = 1;
    setsockopt(server_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(static_cast<uint16_t>(port_));

    if (bind(server_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        close(server_fd_);
        server_fd_ = -1;
        return false;
    }

    if (listen(server_fd_, 32) < 0) {
        close(server_fd_);
        server_fd_ = -1;
        return false;
    }

    running_ = true;
    std::cout << "[AlgoEngine C++20] Daemon listening on http://127.0.0.1:" << port_ << std::endl;

    while (running_) {
        sockaddr_in client_addr{};
        socklen_t len = sizeof(client_addr);
        int client_fd = accept(server_fd_, reinterpret_cast<sockaddr*>(&client_addr), &len);
        if (client_fd < 0) {
            if (!running_) break;
            continue;
        }
        std::thread(&HttpServer::handle_client, this, client_fd).detach();
    }
    return true;
}

void HttpServer::stop() {
    running_ = false;
    if (server_fd_ >= 0) {
        shutdown(server_fd_, SHUT_RDWR);
        close(server_fd_);
        server_fd_ = -1;
    }
}

void HttpServer::handle_client(int client_fd) {
    std::string raw;
    char buf[4096];
    size_t content_length = 0;
    size_t header_end = std::string::npos;

    while (true) {
        ssize_t n = recv(client_fd, buf, sizeof(buf), 0);
        if (n <= 0) break;
        raw.append(buf, static_cast<size_t>(n));

        if (header_end == std::string::npos) {
            header_end = raw.find("\r\n\r\n");
            if (header_end != std::string::npos) {
                std::string hdrs = raw.substr(0, header_end);
                std::string low = hdrs;
                std::transform(low.begin(), low.end(), low.begin(), ::tolower);
                size_t cl_pos = low.find("content-length:");
                if (cl_pos != std::string::npos) {
                    size_t line_end = low.find("\r\n", cl_pos);
                    std::string val = low.substr(cl_pos + 15, line_end - (cl_pos + 15));
                    try { content_length = std::stoul(val); } catch (...) {}
                }
            }
        }
        if (header_end != std::string::npos && raw.size() >= header_end + 4 + content_length) {
            break;
        }
    }

    if (header_end == std::string::npos) {
        close(client_fd);
        return;
    }

    std::istringstream req_line_stream(raw.substr(0, raw.find("\r\n")));
    std::string method, path;
    req_line_stream >> method >> path;

    std::string body = raw.substr(header_end + 4, content_length);
    int status_code = 200;
    std::string resp_body = route_request(method, path, body, status_code);

    std::ostringstream resp;
    resp << "HTTP/1.1 " << status_code << (status_code == 200 ? " OK" : " ERROR") << "\r\n";
    resp << "Content-Type: application/json\r\n";
    resp << "Access-Control-Allow-Origin: *\r\n";
    resp << "Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS\r\n";
    resp << "Access-Control-Allow-Headers: Content-Type\r\n";
    resp << "Content-Length: " << resp_body.size() << "\r\n";
    resp << "Connection: close\r\n\r\n";
    resp << resp_body;

    std::string out = resp.str();
    send(client_fd, out.data(), out.size(), 0);
    close(client_fd);
}

std::string HttpServer::route_request(const std::string& method, const std::string& path, const std::string& body, int& status_code) {
    if (method == "OPTIONS") {
        status_code = 204;
        return "";
    }

    if (method == "GET" && path == "/health") {
        json::Value res(json::Object{});
        res["status"] = "ok";
        res["engine"] = "cpp20-algo-engine-v2";
        res["activeAccountId"] = accounts_.active_account_id();
        res["accountCount"] = static_cast<int>(accounts_.list_accounts().size());
        res["killSwitch"] = risk_.is_global_kill_switch_active();
        return res.dump();
    }

    // Account Vault Management
    if (method == "GET" && path == "/accounts") {
        json::Array arr;
        for (const auto& acc : accounts_.list_accounts()) {
            arr.push_back(serialize_account(acc));
        }
        json::Value res(json::Object{});
        res["activeId"] = accounts_.active_account_id();
        res["accounts"] = arr;
        return res.dump();
    }

    if (method == "POST" && path == "/accounts") {
        try {
            auto j = json::parse(body);
            BrokerAccount acc;
            acc.id = j.get("id").as_string();
            acc.label = j.get("label").as_string("Trading Account");
            acc.is_live = j.get("isLive").as_bool(false);
            acc.provider = provider_from_string(j.get("provider").as_string("ALPACA_PAPER"), acc.is_live);
            acc.api_key = j.get("apiKey").as_string();
            acc.api_secret = j.get("apiSecret").as_string();
            acc.account_id = j.get("accountId").as_string();
            acc.base_url = j.get("baseUrl").as_string();

            auto saved = accounts_.upsert_account(std::move(acc));
            json::Value res(json::Object{});
            res["success"] = true;
            res["account"] = serialize_account(saved);
            res["activeId"] = accounts_.active_account_id();
            return res.dump();
        } catch (const std::exception& e) {
            status_code = 400;
            json::Value err(json::Object{});
            err["error"] = e.what();
            return err.dump();
        }
    }

    if (method == "POST" && path == "/accounts/active") {
        try {
            auto j = json::parse(body);
            std::string id = j.get("id").as_string();
            if (!accounts_.set_active_account(id)) {
                status_code = 404;
                json::Value err(json::Object{});
                err["error"] = "Account not found";
                return err.dump();
            }
            json::Value res(json::Object{});
            res["success"] = true;
            res["activeId"] = id;
            return res.dump();
        } catch (const std::exception& e) {
            status_code = 400;
            json::Value err(json::Object{});
            err["error"] = e.what();
            return err.dump();
        }
    }

    if (method == "DELETE" && path.rfind("/accounts/", 0) == 0) {
        std::string id = path.substr(10);
        if (!accounts_.remove_account(id)) {
            status_code = 404;
            json::Value err(json::Object{});
            err["error"] = "Account not found";
            return err.dump();
        }
        json::Value res(json::Object{});
        res["success"] = true;
        res["activeId"] = accounts_.active_account_id();
        return res.dump();
    }

    // Risk & Sub-Wallet Routes
    if (method == "GET" && path == "/risk/wallets") {
        json::Array arr;
        for (const auto& w : risk_.list_wallets()) {
            arr.push_back(serialize_wallet(w));
        }
        json::Value res(json::Object{});
        res["killSwitch"] = risk_.is_global_kill_switch_active();
        res["satelliteCapPct"] = risk_.satellite_cap_pct();
        res["wallets"] = arr;
        return res.dump();
    }

    if (method == "POST" && (path == "/risk/kill-switch" || path == "/api/engine/kill-switch")) {
        try {
            auto j = json::parse(body);
            bool active = j.get("active").as_bool(true);
            risk_.set_global_kill_switch(active);
            ledger_.record({"", "KILL_SWITCH", "*", "*", active ? "HALTED" : "RESUMED", 0.0, 0.0,
                            active ? "Global kill switch activated" : "Global kill switch cleared"});
            json::Value res(json::Object{});
            res["success"] = true;
            res["killSwitch"] = risk_.is_global_kill_switch_active();
            return res.dump();
        } catch (const std::exception& e) {
            status_code = 400;
            json::Value err(json::Object{});
            err["error"] = e.what();
            return err.dump();
        }
    }

    if (method == "GET" && path == "/universe") {
        json::Array arr;
        for (const auto& u : universe_.list_all()) {
            json::Value obj(json::Object{});
            obj["symbol"] = u.symbol;
            obj["name"] = u.name;
            obj["assetClass"] = asset_class_to_string(u.asset_class);
            obj["preferredProvider"] = provider_to_string(u.preferred_provider);
            obj["benchmarkSymbol"] = u.benchmark_symbol;
            obj["correlationGroup"] = u.correlation_group;
            obj["tier"] = static_cast<int>(u.tier);
            obj["enabled"] = u.enabled;
            arr.push_back(std::move(obj));
        }
        json::Value res(json::Object{});
        res["symbols"] = arr;
        return res.dump();
    }

    if (method == "POST" && path == "/universe/toggle") {
        try {
            auto j = json::parse(body);
            std::string sym = j.get("symbol").as_string();
            bool enabled = j.get("enabled").as_bool(true);
            if (!universe_.toggle_symbol(sym, enabled)) {
                auto entry = MarketUniverse::classify_symbol(sym);
                entry.enabled = enabled;
                universe_.upsert_symbol(entry);
            }
            json::Value res(json::Object{});
            res["success"] = true;
            res["symbol"] = sym;
            res["enabled"] = enabled;
            return res.dump();
        } catch (const std::exception& e) {
            status_code = 400;
            json::Value err(json::Object{});
            err["error"] = e.what();
            return err.dump();
        }
    }

    if (method == "GET" && path == "/scanner/top") {
        auto results = scanner_.cached_results();
        std::string scan_err;
        if (results.empty()) {
            results = scanner_.scan_now(scan_err, true);
        }
        json::Array arr;
        for (const auto& r : results) {
            json::Value obj(json::Object{});
            obj["symbol"] = r.symbol;
            obj["assetClass"] = r.asset_class;
            obj["correlationGroup"] = r.correlation_group;
            obj["tier"] = r.tier;
            obj["regime"] = r.regime;
            obj["strategyId"] = r.strategy_id;
            obj["side"] = r.side;
            obj["entryPrice"] = r.entry_price;
            obj["stopLoss"] = r.stop_loss;
            obj["takeProfit"] = r.take_profit;
            obj["confidenceScore"] = r.confidence_score;
            obj["relativeStrength"] = r.relative_strength;
            obj["wfoExpectancy"] = r.wfo_expectancy;
            obj["wfoSharpe"] = r.wfo_sharpe;
            obj["wfoPassed"] = r.wfo_passed;
            obj["riskApproved"] = r.risk_approved;
            obj["sizedQuantity"] = r.sized_quantity;
            obj["compositeScore"] = r.composite_score;
            obj["statusNote"] = r.status_note;
            arr.push_back(std::move(obj));
        }
        json::Value regimes_obj(json::Object{});
        for (const auto& [k, v] : scanner_.benchmark_regimes()) {
            regimes_obj[k] = v;
        }
        json::Value res(json::Object{});
        res["lastScanUtc"] = scanner_.last_scan_utc();
        if (!scan_err.empty()) res["error"] = scan_err;
        res["regimes"] = regimes_obj;
        res["results"] = arr;
        return res.dump();
    }

    if (method == "POST" && path == "/scanner/scan") {
        std::string scan_err;
        auto results = scanner_.scan_now(scan_err);
        json::Value res(json::Object{});
        res["success"] = scan_err.empty();
        res["count"] = static_cast<int>(results.size());
        res["lastScanUtc"] = scanner_.last_scan_utc();
        if (!scan_err.empty()) res["error"] = scan_err;
        return res.dump();
    }

    if (method == "POST" && path == "/scanner/watchlist") {
        try {
            auto j = json::parse(body);
            std::vector<std::string> syms;
            for (const auto& s : j.get("symbols").as_array()) {
                syms.push_back(s.as_string());
            }
            scanner_.set_watchlist(std::move(syms));
            json::Value res(json::Object{});
            res["success"] = true;
            return res.dump();
        } catch (const std::exception& e) {
            status_code = 400;
            json::Value err(json::Object{});
            err["error"] = e.what();
            return err.dump();
        }
    }

    if (method == "POST" && path == "/mt5/bridge/sync") {
        try {
            auto j = json::parse(body);
            AccountSummary acct;
            acct.account_number = j.get("accountNumber").as_string("MT5_LOCAL");
            acct.currency = j.get("currency").as_string("USD");
            acct.status = "ACTIVE";
            acct.cash = j.get("balance").as_number();
            acct.equity = j.get("equity").as_number();
            acct.buying_power = j.get("freeMargin").as_number();
            acct.margin_used = j.get("margin").as_number();

            std::vector<Position> positions;
            for (const auto& item : j.get("positions").as_array()) {
                Position p;
                p.ticker = item.get("symbol").as_string();
                p.side = item.get("side").as_string("LONG");
                p.quantity = item.get("volume").as_number();
                p.average_price = item.get("openPrice").as_number();
                p.current_price = item.get("currentPrice").as_number();
                p.unrealized_pnl = item.get("profit").as_number();
                p.market_value = p.quantity * p.current_price;
                positions.push_back(std::move(p));
            }

            std::string sym = j.get("symbol").as_string();
            std::string tf = j.get("timeframe").as_string("5m");
            std::vector<OHLCV> candles;
            for (const auto& b : j.get("candles").as_array()) {
                OHLCV c;
                c.time = b.get("time").as_string();
                c.open = b.get("open").as_number();
                c.high = b.get("high").as_number();
                c.low = b.get("low").as_number();
                c.close = b.get("close").as_number();
                c.volume = b.get("volume").as_number(1.0);
                if (c.close > 0.0) candles.push_back(std::move(c));
            }

            Mql5BridgeState::instance().update_snapshot(acct, positions, sym, tf, candles);

            for (const auto& ack : j.get("acks").as_array()) {
                OrderResponse o;
                o.order_id = ack.get("orderId").as_string();
                o.ticker = ack.get("symbol").as_string();
                o.side = ack.get("side").as_string();
                o.type = ack.get("type").as_string("MARKET");
                o.quantity = ack.get("volume").as_number();
                o.filled_qty = ack.get("filledVolume").as_number();
                o.price = ack.get("price").as_number();
                o.lifecycle_status = order_status_from_string(ack.get("status").as_string("filled"));
                o.status = order_status_to_string(o.lifecycle_status);
                o.success = (o.lifecycle_status != OrderLifecycleStatus::REJECTED);
                o.error = ack.get("error").as_string();
                Mql5BridgeState::instance().acknowledge_command(o);
            }

            json::Value res(json::Object{});
            res["success"] = true;
            return res.dump();
        } catch (const std::exception& e) {
            status_code = 400;
            json::Value err(json::Object{});
            err["error"] = e.what();
            return err.dump();
        }
    }

    if (method == "GET" && path == "/mt5/bridge/poll") {
        auto cmds = Mql5BridgeState::instance().pop_pending_commands();
        json::Array arr;
        for (const auto& c : cmds) {
            json::Value obj(json::Object{});
            obj["commandId"] = c.command_id;
            obj["action"] = c.action;
            obj["symbol"] = c.order.ticker;
            obj["side"] = c.order.side;
            obj["type"] = c.order.type;
            obj["volume"] = c.order.quantity;
            if (c.order.limit_price) obj["limitPrice"] = *c.order.limit_price;
            if (c.order.stop_loss) obj["stopLoss"] = *c.order.stop_loss;
            if (c.order.take_profit) obj["takeProfit"] = *c.order.take_profit;
            arr.push_back(std::move(obj));
        }
        json::Value res(json::Object{});
        res["commands"] = arr;
        return res.dump();
    }

    if (method == "GET" && path == "/telemetry/audit") {
        json::Array arr;
        for (const auto& rec : ledger_.recent(50)) {
            json::Value obj(json::Object{});
            obj["timestamp"] = rec.timestamp;
            obj["eventType"] = rec.event_type;
            obj["symbol"] = rec.symbol;
            obj["walletId"] = rec.wallet_id;
            obj["status"] = rec.status;
            obj["quantity"] = rec.quantity;
            obj["frictionRatio"] = rec.friction_ratio;
            obj["reason"] = rec.reason;
            arr.push_back(std::move(obj));
        }
        json::Value res(json::Object{});
        res["records"] = arr;
        return res.dump();
    }

    if (method == "POST" && path == "/validation/monte-carlo") {
        try {
            auto j = json::parse(body);
            std::vector<double> returns;
            for (const auto& v : j.get("returns").as_array()) {
                returns.push_back(v.as_number());
            }
            int iterations = j.get("iterations").as_int(500);
            auto mc = ValidationEngine::run_monte_carlo(returns, iterations);
            json::Value res(json::Object{});
            res["iterations"] = mc.iterations;
            res["medianReturnPct"] = mc.median_return_pct;
            res["p95MaxDrawdownPct"] = mc.p95_max_drawdown_pct;
            res["worstLosingStreak"] = mc.worst_losing_streak;
            res["riskOfRuinPct"] = mc.risk_of_ruin_pct;
            return res.dump();
        } catch (const std::exception& e) {
            status_code = 400;
            json::Value err(json::Object{});
            err["error"] = e.what();
            return err.dump();
        }
    }

    if (method == "POST" && path == "/portfolio/bond-analyze") {
        try {
            auto j = json::parse(body);
            auto m = PortfolioMath::analyze_bond(
                j.get("faceValue").as_number(1000.0),
                j.get("couponRate").as_number(0.05),
                j.get("ytm").as_number(0.05),
                j.get("years").as_int(10),
                j.get("paymentsPerYear").as_int(2),
                j.get("rateShiftBps").as_number(100.0)
            );
            json::Value res(json::Object{});
            res["macaulayDuration"] = m.macaulay_duration;
            res["modifiedDuration"] = m.modified_duration;
            res["convexity"] = m.convexity;
            res["dv01"] = m.dv01;
            res["estimatedPriceChangePct"] = m.estimated_price_change_pct;
            return res.dump();
        } catch (const std::exception& e) {
            status_code = 400;
            json::Value err(json::Object{});
            err["error"] = e.what();
            return err.dump();
        }
    }

    if (method == "POST" && path == "/risk/reset-session") {
        std::string wallet_id;
        if (!body.empty()) {
            try {
                auto j = json::parse(body);
                wallet_id = j.get("walletId").as_string();
            } catch (...) {}
        }
        risk_.reset_session(wallet_id);
        json::Value res(json::Object{});
        res["success"] = true;
        return res.dump();
    }

    // Active Broker Routes (with non-overrideable RiskManager gate on /broker/order)
    if (path.rfind("/broker/", 0) == 0) {
        auto active = accounts_.get_active_account();
        if (!active) {
            status_code = 400;
            json::Value err(json::Object{});
            err["connected"] = false;
            err["error"] = "No active broker account configured";
            return err.dump();
        }
        auto adapter = create_broker_adapter(*active);

        if (method == "GET" && path == "/broker/account") {
            return serialize_summary(adapter->get_account()).dump();
        }

        if (method == "GET" && path == "/broker/positions") {
            json::Array arr;
            for (const auto& p : adapter->get_positions()) {
                json::Value obj(json::Object{});
                obj["ticker"] = p.ticker;
                obj["side"] = p.side;
                obj["quantity"] = p.quantity;
                obj["averagePrice"] = p.average_price;
                obj["currentPrice"] = p.current_price;
                obj["unrealizedPnL"] = p.unrealized_pnl;
                obj["marketValue"] = p.market_value;
                arr.push_back(std::move(obj));
            }
            json::Value res(json::Object{});
            res["positions"] = arr;
            return res.dump();
        }

        if (method == "GET" && path == "/broker/orders") {
            json::Array arr;
            for (const auto& o : adapter->get_orders(50)) {
                arr.push_back(serialize_order(o));
            }
            json::Value res(json::Object{});
            res["orders"] = arr;
            return res.dump();
        }

        if (method == "POST" && path == "/broker/order") {
            try {
                auto j = json::parse(body);
                OrderRequest req;
                req.ticker = j.get("ticker").as_string();
                req.side = j.get("side").as_string("BUY");
                req.type = j.get("type").as_string("MARKET");
                req.quantity = j.get("quantity").as_number();
                req.sub_wallet_id = j.get("subWalletId").as_string("SCALP_INTRADAY");
                if (j.contains("limitPrice") && !j.get("limitPrice").is_null()) {
                    req.limit_price = j.get("limitPrice").as_number();
                }
                if (j.contains("stopLoss") && !j.get("stopLoss").is_null()) {
                    req.stop_loss = j.get("stopLoss").as_number();
                }
                if (j.contains("takeProfit") && !j.get("takeProfit").is_null()) {
                    req.take_profit = j.get("takeProfit").as_number();
                }
                req.spread = j.get("spread").as_number(0.0);
                req.estimated_slippage = j.get("estimatedSlippage").as_number(0.0);
                req.comment = j.get("comment").as_string();

                double ref_price = j.get("referencePrice").as_number(req.limit_price.value_or(0.0));
                bool enforce_risk = j.get("enforceRisk").as_bool(true);

                if (enforce_risk) {
                    auto acct = adapter->get_account();
                    double equity = acct.connected ? acct.equity : 0.0;
                    auto sym_meta = MarketUniverse::classify_symbol(req.ticker);
                    auto check = risk_.validate_and_size(req, equity, ref_price, sym_meta.correlation_group);
                    if (!check.approved) {
                        ledger_.record({"", "ORDER_BLOCKED", req.ticker, req.sub_wallet_id, "rejected",
                                        req.quantity, check.friction_ratio, check.rejection_reason});
                        status_code = 403;
                        OrderResponse rej;
                        rej.success = false;
                        rej.ticker = req.ticker;
                        rej.side = req.side;
                        rej.type = req.type;
                        rej.lifecycle_status = OrderLifecycleStatus::REJECTED;
                        rej.status = "rejected";
                        rej.error = "RISK_GUARDRAIL_BLOCKED: " + check.rejection_reason;
                        return serialize_order(rej).dump();
                    }
                    req.quantity = DataHygiene::normalize_quantity(check.sized_quantity, active->provider);
                }

                auto ord = adapter->place_order(req);
                ledger_.record({"", ord.success ? "ORDER_APPROVED" : "ORDER_REJECTED", req.ticker,
                                req.sub_wallet_id, ord.status, req.quantity, 0.0, ord.error});
                if (!ord.success) status_code = 400;
                return serialize_order(ord).dump();
            } catch (const std::exception& e) {
                status_code = 400;
                json::Value err(json::Object{});
                err["success"] = false;
                err["error"] = e.what();
                return err.dump();
            }
        }

        if (method == "DELETE" && path.rfind("/broker/positions/", 0) == 0) {
            std::string sym = path.substr(18);
            std::string err_msg;
            bool ok = adapter->close_position(sym, err_msg);
            if (!ok) status_code = 400;
            json::Value res(json::Object{});
            res["success"] = ok;
            if (!err_msg.empty()) res["error"] = err_msg;
            return res.dump();
        }
    }

    // Regime + Multi-Strategy Matrix Evaluation
    if (method == "POST" && (path == "/strategy/evaluate" || path == "/strategies/evaluate")) {
        try {
            auto j = json::parse(body);
            std::string symbol = j.get("symbol").as_string("UNKNOWN");
            std::vector<OHLCV> ltf_candles;
            for (const auto& item : j.get("candles").as_array()) {
                OHLCV c;
                c.time = item.get("time").as_string();
                c.open = item.get("open").as_number();
                c.high = item.get("high").as_number();
                c.low = item.get("low").as_number();
                c.close = item.get("close").as_number();
                c.volume = item.get("volume").as_number();
                ltf_candles.push_back(std::move(c));
            }
            std::vector<OHLCV> htf_candles;
            for (const auto& item : j.get("htfCandles").as_array()) {
                OHLCV c;
                c.time = item.get("time").as_string();
                c.open = item.get("open").as_number();
                c.high = item.get("high").as_number();
                c.low = item.get("low").as_number();
                c.close = item.get("close").as_number();
                c.volume = item.get("volume").as_number();
                htf_candles.push_back(std::move(c));
            }

            StrategyParams params;
            auto signals = StrategyMatrix::evaluate_all(symbol, htf_candles, ltf_candles, params);
            auto best = StrategyMatrix::select_best_signal(signals);
            MarketRegime regime = RegimeClassifier::classify(htf_candles.empty() ? ltf_candles : htf_candles);

            json::Array sig_arr;
            for (const auto& s : signals) sig_arr.push_back(serialize_signal(s));

            json::Value res(json::Object{});
            res["symbol"] = symbol;
            res["regime"] = regime_to_string(regime);
            res["bestSignal"] = serialize_signal(best);
            res["signals"] = sig_arr;
            return res.dump();
        } catch (const std::exception& e) {
            status_code = 400;
            json::Value err(json::Object{});
            err["error"] = e.what();
            return err.dump();
        }
    }

    status_code = 404;
    json::Value err(json::Object{});
    err["error"] = "Not Found";
    return err.dump();
}

} // namespace algo
