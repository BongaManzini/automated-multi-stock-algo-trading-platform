#include "account_manager.hpp"
#include "data_hygiene.hpp"
#include "indicators.hpp"
#include "json_min.hpp"
#include "market_data.hpp"
#include "mql5_bridge.hpp"
#include "portfolio_math.hpp"
#include "risk_manager.hpp"
#include "scanner.hpp"
#include "strategy_engine.hpp"
#include "telemetry_ledger.hpp"
#include "universe.hpp"
#include "validation_engine.hpp"
#include "vault.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <vector>

int main() {
    // 1. Test AES-256 Local Vault encrypt/decrypt
    {
        std::string secret = R"({"apiKey":"PK123","apiSecret":"SK999"})";
        std::string blob = algo::LocalVault::encrypt(secret, "strong-passphrase");
        assert(blob.rfind("VAULT1:", 0) == 0);
        std::string recovered;
        assert(algo::LocalVault::decrypt(blob, "strong-passphrase", recovered));
        assert(recovered == secret);
        std::string wrong;
        assert(!algo::LocalVault::decrypt(blob, "wrong-passphrase", wrong));
    }

    // 2. Test Layer A DataHygiene (look-ahead bias check + lot normalization)
    {
        std::vector<algo::OHLCV> bad = {
            {"2026-01-02T00:00:00Z", 100, 101, 99, 100, 1000},
            {"2026-01-01T00:00:00Z", 100, 101, 99, 100, 1000}
        };
        std::string err;
        assert(!algo::DataHygiene::validate_point_in_time(bad, err));
        assert(algo::DataHygiene::normalize_quantity(1.239, algo::BrokerProvider::METAAPI_MT5) == 1.23);
    }

    // 3. Test Regime A (Sustained Downtrend) blocks blind buy-the-dip
    {
        std::vector<algo::OHLCV> downtrend;
        for (int i = 0; i < 60; ++i) {
            double p = 200.0 - i * 1.2;
            downtrend.push_back({"2026-01-01", p + 0.5, p + 1.0, p - 0.8, p, 1500.0});
        }
        auto regime = algo::RegimeClassifier::classify(downtrend);
        assert(regime == algo::MarketRegime::SUSTAINED_DOWNTREND);

        algo::StrategyParams params;
        params.allow_short_fade_in_downtrend = false;
        params.allow_macro_accumulation = false;
        auto signals = algo::StrategyMatrix::evaluate_all("SPY", downtrend, downtrend, params);
        assert(!signals.empty());
        assert(signals.front().side == algo::SignalType::HOLD);
        assert(signals.front().strategy_id == "REGIME_A_CAPITAL_PRESERVATION");
    }

    // 4. Test RiskManager: 10% Core-Satellite Cap, 0.5% Sizing, Friction Filter & 3-Loss Circuit Breaker
    {
        algo::RiskManager risk;
        assert(risk.satellite_cap_pct() == 10.0);

        algo::OrderRequest req;
        req.ticker = "AAPL";
        req.side = "BUY";
        req.type = "MARKET";
        req.quantity = 1000.0;
        req.sub_wallet_id = "SCALP_INTRADAY";

        // Reject missing stop loss
        auto no_sl = risk.validate_and_size(req, 100000.0, 150.0);
        assert(!no_sl.approved);

        // Total equity $100k -> 10% Satellite = $10k -> 30% SCALP_INTRADAY = $3k -> 0.5% risk = $15
        // Stop distance $3 -> max 5 shares
        req.stop_loss = 147.0;
        req.take_profit = 156.0;
        auto ok = risk.validate_and_size(req, 100000.0, 150.0);
        assert(ok.approved);
        assert(ok.sized_quantity == 5.0);

        // Friction filter: spread + slippage = $1.50 > 20% of $6.00 ($1.20) -> rejected
        req.spread = 1.00;
        req.estimated_slippage = 0.50;
        auto high_friction = risk.validate_and_size(req, 100000.0, 150.0);
        assert(!high_friction.approved);
        assert(high_friction.rejection_reason.find("FRICTION_FILTER_REJECTED") != std::string::npos);
        req.spread = 0.0;
        req.estimated_slippage = 0.0;

        // 3 consecutive losses circuit breaker locks SCALP_INTRADAY, ORB_MOMENTUM remains open
        risk.record_trade_outcome("SCALP_INTRADAY", -5.0, 100000.0);
        risk.record_trade_outcome("SCALP_INTRADAY", -5.0, 100000.0);
        risk.record_trade_outcome("SCALP_INTRADAY", -5.0, 100000.0);
        assert(!risk.validate_and_size(req, 100000.0, 150.0).approved);

        req.sub_wallet_id = "ORB_MOMENTUM";
        assert(risk.validate_and_size(req, 100000.0, 150.0).approved);

        // Explicit session reset unlocks SCALP_INTRADAY
        req.sub_wallet_id = "SCALP_INTRADAY";
        risk.reset_session("SCALP_INTRADAY");
        assert(risk.validate_and_size(req, 100000.0, 150.0).approved);

        // Global kill switch halts everything
        risk.set_global_kill_switch(true);
        assert(!risk.validate_and_size(req, 100000.0, 150.0).approved);
    }

    // 5. Test Layer C Fixed Income & NPV Math + Layer E Monte Carlo & TelemetryLedger
    {
        double npv = algo::PortfolioMath::compute_npv(1000.0, {400.0, 400.0, 400.0}, 0.08);
        assert(npv > 30.0);

        auto bond = algo::PortfolioMath::analyze_bond(1000.0, 0.05, 0.05, 10, 2, 100.0);
        assert(bond.modified_duration > 7.0 && bond.modified_duration < 8.5);
        assert(bond.convexity > 50.0);
        assert(bond.estimated_price_change_pct < 0.0);

        auto mc = algo::ValidationEngine::run_monte_carlo({1.2, -0.5, 0.8, -0.5, 1.5, -0.4}, 200);
        assert(mc.iterations == 200);
        assert(mc.p95_max_drawdown_pct >= 0.0);

        const std::string log_path = "/tmp/test_telemetry.jsonl";
        std::remove(log_path.c_str());
        algo::TelemetryLedger ledger(log_path);
        ledger.record({"", "ORDER_BLOCKED", "AAPL", "SCALP_INTRADAY", "rejected", 5.0, 0.25, "Friction > 20%"});
        assert(ledger.recent(10).size() == 1);
        std::remove(log_path.c_str());
    }

    // 6. Test Encrypted AccountManager persistence & provider switching
    {
        const std::string tmp_file = "/tmp/test_algo_accounts_v2.vault";
        std::remove(tmp_file.c_str());

        algo::AccountManager mgr(tmp_file, "unit-test-pass");
        algo::BrokerAccount alpaca;
        alpaca.id = "alpaca_paper";
        alpaca.label = "Alpaca Paper";
        alpaca.provider = algo::BrokerProvider::ALPACA_PAPER;
        alpaca.api_key = "PK_TEST";
        alpaca.api_secret = "SK_TEST";
        mgr.upsert_account(alpaca);

        algo::BrokerAccount mt5;
        mt5.id = "mt5_demo";
        mt5.label = "MT5 MetaApi";
        mt5.provider = algo::BrokerProvider::METAAPI_MT5;
        mt5.api_key = "METAAPI_TOKEN";
        mt5.account_id = "mt5-uuid";
        mgr.upsert_account(mt5);

        assert(mgr.set_active_account("mt5_demo"));

        algo::AccountManager reloaded(tmp_file, "unit-test-pass");
        assert(reloaded.list_accounts().size() == 2);
        assert(reloaded.active_account_id() == "mt5_demo");
        assert(reloaded.get_active_account()->provider == algo::BrokerProvider::METAAPI_MT5);
        std::remove(tmp_file.c_str());
    }

    // 7. Test MarketDataFetcher parsers (Alpaca & MetaApi) + TopChartsScanner scoring
    {
        std::string alpaca_json = R"({"bars":{"AAPL":[{"t":"2026-01-01T00:00:00Z","o":180,"h":182,"l":179,"c":181,"v":5000}]}})";
        auto abars = algo::MarketDataFetcher::parse_alpaca_bars_json(alpaca_json, "AAPL");
        assert(abars.size() == 1 && abars[0].close == 181.0);

        std::string meta_json = R"([{"time":"2026-01-01T00:00:00Z","open":2600,"high":2610,"low":2595,"close":2605,"tickVolume":120}])";
        auto mbars = algo::MarketDataFetcher::parse_metaapi_candles_json(meta_json);
        assert(mbars.size() == 1 && mbars[0].close == 2605.0);

        std::vector<algo::OHLCV> trend;
        for (int i = 0; i < 65; ++i) {
            double p = 100.0 + i * 0.5;
            trend.push_back({"2026-01-01", p - 0.3, p + 0.6, p - 0.5, p, 2000.0});
        }
        algo::RiskManager risk;
        auto scored = algo::TopChartsScanner::score_symbol("NVDA", trend, trend, risk, 100000.0);
        assert(scored.symbol == "NVDA");
        assert(scored.composite_score >= 0.0 && scored.composite_score <= 100.0);
    }

    // 8. Test MarketUniverse AssetClass & Broker Routing, Correlation Group Cap, and Tiered Scheduling
    {
        auto qqq = algo::MarketUniverse::classify_symbol("QQQ");
        auto nvda = algo::MarketUniverse::classify_symbol("NVDA");
        auto xau = algo::MarketUniverse::classify_symbol("XAUUSD");
        auto eurusd = algo::MarketUniverse::classify_symbol("EURUSD");
        auto btc = algo::MarketUniverse::classify_symbol("BTC/USD");
        auto tlt = algo::MarketUniverse::classify_symbol("TLT");

        assert(qqq.asset_class == algo::AssetClass::INDEX_ETF);
        assert(nvda.asset_class == algo::AssetClass::EQUITY);
        assert(xau.asset_class == algo::AssetClass::COMMODITY && xau.preferred_provider == algo::BrokerProvider::METAAPI_MT5);
        assert(eurusd.asset_class == algo::AssetClass::FOREX && eurusd.preferred_provider == algo::BrokerProvider::METAAPI_MT5);
        assert(btc.asset_class == algo::AssetClass::CRYPTO && btc.preferred_provider == algo::BrokerProvider::ALPACA_PAPER);
        assert(tlt.asset_class == algo::AssetClass::FIXED_INCOME);

        // Correlation group cap: 1.0% max combined simultaneous risk across US_TECH_BETA (QQQ + NVDA)
        algo::RiskManager risk;
        algo::OrderRequest req;
        req.ticker = "NVDA";
        req.side = "BUY";
        req.type = "MARKET";
        req.quantity = 5.0;
        req.stop_loss = 147.0;
        req.sub_wallet_id = "SCALP_INTRADAY";
        // Simulate 0.99% already open in US_TECH_BETA
        risk.record_open_correlation_risk("US_TECH_BETA", 0.99);
        auto blocked = risk.validate_and_size(req, 100000.0, 150.0, "US_TECH_BETA");
        assert(!blocked.approved);
        assert(blocked.rejection_reason.find("CORRELATION_GROUP_CAP_EXCEEDED") != std::string::npos);

        // Tiered scan scheduling: tick 1 = Tier 1 only, tick 5 = Tier 1 + Tier 2, tick 15 = Tier 1 + 2 + 3
        const std::string tmp_u = "/tmp/test_universe.json";
        std::remove(tmp_u.c_str());
        algo::MarketUniverse universe(tmp_u);
        auto t1 = universe.get_due_symbols(1);
        auto t5 = universe.get_due_symbols(5);
        auto t15 = universe.get_due_symbols(15);
        assert(!t1.empty());
        assert(t5.size() > t1.size());
        assert(t15.size() > t5.size());
        std::remove(tmp_u.c_str());
    }

    // 9. Test MQL5 Local EA Bridge (Sync -> Order Queued as NEW -> EA Poll -> EA Ack -> FILLED)
    {
        auto& bridge = algo::Mql5BridgeState::instance();
        bridge.clear_for_test();

        algo::BrokerAccount mt5_local;
        mt5_local.id = "mt5_local_ea";
        mt5_local.provider = algo::BrokerProvider::MQL5_EA_BRIDGE_HOOK;
        auto adapter = algo::create_broker_adapter(mt5_local);

        assert(!adapter->get_account().connected);

        algo::AccountSummary snap;
        snap.account_number = "5012345";
        snap.cash = 10000.0;
        snap.equity = 10000.0;
        snap.buying_power = 9500.0;
        bridge.update_snapshot(snap, {}, "XAUUSD", "5m", {
            {"2026-12-22T12:00:00Z", 2620.0, 2625.0, 2618.0, 2623.0, 500.0}
        });

        assert(adapter->get_account().connected);
        assert(adapter->get_account().equity == 10000.0);

        std::string err;
        auto bars = algo::MarketDataFetcher::fetch_candles(mt5_local, "XAUUSD", "5m", 50, err);
        assert(bars.size() == 1 && bars[0].close == 2623.0);

        algo::OrderRequest ord;
        ord.ticker = "XAUUSD";
        ord.side = "BUY";
        ord.type = "MARKET";
        ord.quantity = 0.05;
        ord.stop_loss = 2610.0;
        ord.take_profit = 2645.0;
        auto placed = adapter->place_order(ord);
        assert(placed.success && placed.status == "new"); // Not optimistically filled

        auto polled = bridge.pop_pending_commands();
        assert(polled.size() == 1 && polled[0].order.ticker == "XAUUSD");

        algo::OrderResponse ack = placed;
        ack.filled_qty = 0.05;
        ack.price = 2623.5;
        ack.lifecycle_status = algo::OrderLifecycleStatus::FILLED;
        ack.status = "filled";
        bridge.acknowledge_command(ack);

        auto orders = adapter->get_orders(10);
        assert(!orders.empty() && orders[0].status == "filled" && orders[0].filled_qty == 0.05);
        bridge.clear_for_test();
    }

    std::cout << "All C++ AlgoEngine Quant Stack tests passed!" << std::endl;
    return 0;
}
