#include "universe.hpp"
#include "json_min.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace algo {

MarketUniverse::MarketUniverse(std::string storage_path)
    : storage_path_(std::move(storage_path)) {
    if (!load()) {
        seed_defaults();
        save();
    }
}

void MarketUniverse::seed_defaults() {
    std::lock_guard<std::mutex> lock(mutex_);
    symbols_ = {
        // 1. Broad Market Indices & Benchmarks
        {"QQQ", "Invesco QQQ (Nasdaq-100)", AssetClass::INDEX_ETF, BrokerProvider::ALPACA_PAPER, "SPY", "US_TECH_BETA", ScanTier::TIER_1_60S, true},
        {"SPY", "SPDR S&P 500 ETF", AssetClass::INDEX_ETF, BrokerProvider::ALPACA_PAPER, "SPY", "US_TECH_BETA", ScanTier::TIER_1_60S, true},
        {"DIA", "SPDR Dow Jones ETF", AssetClass::INDEX_ETF, BrokerProvider::ALPACA_PAPER, "SPY", "US_VALUE", ScanTier::TIER_2_5M, true},
        {"IWM", "iShares Russell 2000", AssetClass::INDEX_ETF, BrokerProvider::ALPACA_PAPER, "SPY", "US_SMALL_CAP", ScanTier::TIER_2_5M, true},
        {"VTI", "Vanguard Total US Market", AssetClass::INDEX_ETF, BrokerProvider::ALPACA_PAPER, "SPY", "US_TECH_BETA", ScanTier::TIER_3_15M, true},
        {"VT", "Vanguard Total World", AssetClass::INDEX_ETF, BrokerProvider::ALPACA_PAPER, "SPY", "GLOBAL_EQUITY", ScanTier::TIER_3_15M, true},
        {"NAS100", "Nasdaq 100 CFD", AssetClass::INDEX_CFD, BrokerProvider::METAAPI_MT5, "US500", "US_TECH_BETA", ScanTier::TIER_1_60S, true},
        {"US500", "S&P 500 CFD", AssetClass::INDEX_CFD, BrokerProvider::METAAPI_MT5, "US500", "US_TECH_BETA", ScanTier::TIER_2_5M, true},
        {"US30", "Dow Jones 30 CFD", AssetClass::INDEX_CFD, BrokerProvider::METAAPI_MT5, "US500", "US_VALUE", ScanTier::TIER_2_5M, true},
        {"GER40", "DAX 40 CFD", AssetClass::INDEX_CFD, BrokerProvider::METAAPI_MT5, "US500", "EU_EQUITY", ScanTier::TIER_2_5M, true},

        // 2. Top Mega-Cap & Sector Leader Equities
        {"NVDA", "NVIDIA Corp.", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "QQQ", "US_TECH_BETA", ScanTier::TIER_2_5M, true},
        {"AAPL", "Apple Inc.", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "QQQ", "US_TECH_BETA", ScanTier::TIER_2_5M, true},
        {"MSFT", "Microsoft Corp.", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "QQQ", "US_TECH_BETA", ScanTier::TIER_2_5M, true},
        {"GOOGL", "Alphabet Inc.", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "QQQ", "US_TECH_BETA", ScanTier::TIER_2_5M, true},
        {"AMZN", "Amazon.com Inc.", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "QQQ", "US_TECH_BETA", ScanTier::TIER_2_5M, true},
        {"META", "Meta Platforms", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "QQQ", "US_TECH_BETA", ScanTier::TIER_2_5M, true},
        {"TSLA", "Tesla Inc.", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "QQQ", "US_TECH_BETA", ScanTier::TIER_2_5M, true},
        {"AVGO", "Broadcom Inc.", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "QQQ", "US_TECH_BETA", ScanTier::TIER_2_5M, true},
        {"AMD", "Advanced Micro Devices", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "QQQ", "US_TECH_BETA", ScanTier::TIER_2_5M, true},
        {"BRK.B", "Berkshire Hathaway", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "SPY", "US_VALUE", ScanTier::TIER_2_5M, true},
        {"JNJ", "Johnson & Johnson", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "SPY", "US_DEFENSIVE", ScanTier::TIER_2_5M, true},
        {"UNH", "UnitedHealth Group", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "SPY", "US_DEFENSIVE", ScanTier::TIER_2_5M, true},
        {"PG", "Procter & Gamble", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "SPY", "US_DEFENSIVE", ScanTier::TIER_2_5M, true},
        {"KO", "Coca-Cola Co.", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "SPY", "US_DEFENSIVE", ScanTier::TIER_2_5M, true},
        {"JPM", "JPMorgan Chase", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "SPY", "US_FINANCIALS", ScanTier::TIER_2_5M, true},
        {"V", "Visa Inc.", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "SPY", "US_FINANCIALS", ScanTier::TIER_2_5M, true},
        {"XOM", "Exxon Mobil", AssetClass::EQUITY, BrokerProvider::ALPACA_PAPER, "SPY", "ENERGY", ScanTier::TIER_2_5M, true},

        // 3. Precious Metals & Commodities
        {"XAUUSD", "Gold Spot (MT)", AssetClass::COMMODITY, BrokerProvider::METAAPI_MT5, "EURUSD", "METALS_GOLD", ScanTier::TIER_1_60S, true},
        {"XAGUSD", "Silver Spot (MT)", AssetClass::COMMODITY, BrokerProvider::METAAPI_MT5, "XAUUSD", "METALS_GOLD", ScanTier::TIER_2_5M, true},
        {"USOIL", "WTI Crude Oil (MT)", AssetClass::COMMODITY, BrokerProvider::METAAPI_MT5, "XAUUSD", "ENERGY", ScanTier::TIER_2_5M, true},
        {"GLD", "SPDR Gold Shares", AssetClass::COMMODITY, BrokerProvider::ALPACA_PAPER, "SPY", "METALS_GOLD", ScanTier::TIER_2_5M, true},
        {"SLV", "iShares Silver Trust", AssetClass::COMMODITY, BrokerProvider::ALPACA_PAPER, "GLD", "METALS_GOLD", ScanTier::TIER_2_5M, true},
        {"USO", "United States Oil Fund", AssetClass::COMMODITY, BrokerProvider::ALPACA_PAPER, "SPY", "ENERGY", ScanTier::TIER_2_5M, true},

        // 4. Major Forex Pairs
        {"EURUSD", "Euro / US Dollar", AssetClass::FOREX, BrokerProvider::METAAPI_MT5, "EURUSD", "FX_USD_MAJORS", ScanTier::TIER_1_60S, true},
        {"GBPUSD", "British Pound / USD", AssetClass::FOREX, BrokerProvider::METAAPI_MT5, "EURUSD", "FX_USD_MAJORS", ScanTier::TIER_2_5M, true},
        {"USDJPY", "US Dollar / Japanese Yen", AssetClass::FOREX, BrokerProvider::METAAPI_MT5, "EURUSD", "FX_JPY", ScanTier::TIER_2_5M, true},
        {"AUDUSD", "Australian Dollar / USD", AssetClass::FOREX, BrokerProvider::METAAPI_MT5, "EURUSD", "FX_COMMODITY", ScanTier::TIER_2_5M, true},
        {"USDZAR", "US Dollar / South African Rand", AssetClass::FOREX, BrokerProvider::METAAPI_MT5, "EURUSD", "FX_EM", ScanTier::TIER_2_5M, true},

        // 5. Digital Assets & Crypto-Linked Equities
        {"BTC/USD", "Bitcoin Spot", AssetClass::CRYPTO, BrokerProvider::ALPACA_PAPER, "BTC/USD", "CRYPTO_BETA", ScanTier::TIER_1_60S, true},
        {"ETH/USD", "Ethereum Spot", AssetClass::CRYPTO, BrokerProvider::ALPACA_PAPER, "BTC/USD", "CRYPTO_BETA", ScanTier::TIER_2_5M, true},
        {"SOL/USD", "Solana Spot", AssetClass::CRYPTO, BrokerProvider::ALPACA_PAPER, "BTC/USD", "CRYPTO_BETA", ScanTier::TIER_2_5M, true},
        {"MSTR", "MicroStrategy Inc.", AssetClass::CRYPTO_EQUITY, BrokerProvider::ALPACA_PAPER, "BTC/USD", "CRYPTO_BETA", ScanTier::TIER_2_5M, true},
        {"COIN", "Coinbase Global", AssetClass::CRYPTO_EQUITY, BrokerProvider::ALPACA_PAPER, "BTC/USD", "CRYPTO_BETA", ScanTier::TIER_2_5M, true},

        // 6. Fixed Income & Capital Preservation Benchmarks
        {"TLT", "20+ Year Treasury Bond ETF", AssetClass::FIXED_INCOME, BrokerProvider::ALPACA_PAPER, "IEF", "RATES_DURATION", ScanTier::TIER_3_15M, true},
        {"IEF", "7-10 Year Treasury ETF", AssetClass::FIXED_INCOME, BrokerProvider::ALPACA_PAPER, "IEF", "RATES_DURATION", ScanTier::TIER_3_15M, true},
        {"SHY", "1-3 Year Treasury ETF", AssetClass::FIXED_INCOME, BrokerProvider::ALPACA_PAPER, "SHY", "CASH_PROXY", ScanTier::TIER_3_15M, true},
        {"TIP", "TIPS Inflation-Protected ETF", AssetClass::FIXED_INCOME, BrokerProvider::ALPACA_PAPER, "IEF", "RATES_DURATION", ScanTier::TIER_3_15M, true},
        {"BIL", "1-3 Month T-Bill ETF", AssetClass::FIXED_INCOME, BrokerProvider::ALPACA_PAPER, "BIL", "CASH_PROXY", ScanTier::TIER_3_15M, true}
    };
}

bool MarketUniverse::load() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ifstream in(storage_path_);
    if (!in.is_open()) return false;

    std::ostringstream ss;
    ss << in.rdbuf();
    try {
        auto root = json::parse(ss.str());
        symbols_.clear();
        for (const auto& item : root.get("symbols").as_array()) {
            UniverseSymbol u;
            u.symbol = item.get("symbol").as_string();
            u.name = item.get("name").as_string();
            u.asset_class = asset_class_from_string(item.get("assetClass").as_string("EQUITY"));
            u.preferred_provider = provider_from_string(item.get("preferredProvider").as_string("ALPACA_PAPER"));
            u.benchmark_symbol = item.get("benchmarkSymbol").as_string("SPY");
            u.correlation_group = item.get("correlationGroup").as_string("US_EQUITIES");
            int t = item.get("tier").as_int(2);
            u.tier = (t == 1) ? ScanTier::TIER_1_60S : (t == 3 ? ScanTier::TIER_3_15M : ScanTier::TIER_2_5M);
            u.enabled = item.get("enabled").as_bool(true);
            if (!u.symbol.empty()) symbols_.push_back(std::move(u));
        }
        return !symbols_.empty();
    } catch (...) {
        return false;
    }
}

bool MarketUniverse::save() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return save_unlocked();
}

bool MarketUniverse::save_unlocked() const {
    json::Array arr;
    for (const auto& u : symbols_) {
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
    json::Value root(json::Object{});
    root["symbols"] = arr;

    std::ofstream out(storage_path_, std::ios::trunc);
    if (!out.is_open()) return false;
    out << root.dump();
    return true;
}

std::vector<UniverseSymbol> MarketUniverse::list_all() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return symbols_;
}

std::vector<UniverseSymbol> MarketUniverse::list_enabled() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<UniverseSymbol> out;
    for (const auto& s : symbols_) {
        if (s.enabled) out.push_back(s);
    }
    return out;
}

std::vector<UniverseSymbol> MarketUniverse::get_due_symbols(int tick_count) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<UniverseSymbol> due;
    for (const auto& s : symbols_) {
        if (!s.enabled) continue;
        if (s.tier == ScanTier::TIER_1_60S) {
            due.push_back(s);
        } else if (s.tier == ScanTier::TIER_2_5M && (tick_count % 5 == 0)) {
            due.push_back(s);
        } else if (s.tier == ScanTier::TIER_3_15M && (tick_count % 15 == 0)) {
            due.push_back(s);
        }
    }
    return due;
}

std::optional<UniverseSymbol> MarketUniverse::find(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& s : symbols_) {
        if (s.symbol == symbol) return s;
    }
    return std::nullopt;
}

bool MarketUniverse::toggle_symbol(const std::string& symbol, bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& s : symbols_) {
        if (s.symbol == symbol) {
            s.enabled = enabled;
            save_unlocked();
            return true;
        }
    }
    return false;
}

void MarketUniverse::upsert_symbol(const UniverseSymbol& entry) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& s : symbols_) {
        if (s.symbol == entry.symbol) {
            s = entry;
            save_unlocked();
            return;
        }
    }
    symbols_.push_back(entry);
    save_unlocked();
}

UniverseSymbol MarketUniverse::classify_symbol(const std::string& symbol) {
    static const MarketUniverse defaults("/tmp/.universe_classify_readonly.json");
    if (auto found = defaults.find(symbol)) {
        return *found;
    }
    UniverseSymbol u;
    u.symbol = symbol;
    u.name = symbol;
    if (symbol.find('/') != std::string::npos || symbol.find("BTC") != std::string::npos || symbol.find("ETH") != std::string::npos || symbol.find("SOL") != std::string::npos) {
        u.asset_class = AssetClass::CRYPTO;
        u.preferred_provider = BrokerProvider::ALPACA_PAPER;
        u.benchmark_symbol = "BTC/USD";
        u.correlation_group = "CRYPTO_BETA";
    } else if (symbol == "XAUUSD" || symbol == "XAGUSD" || symbol == "USOIL" || symbol == "WTI") {
        u.asset_class = AssetClass::COMMODITY;
        u.preferred_provider = BrokerProvider::METAAPI_MT5;
        u.benchmark_symbol = "XAUUSD";
        u.correlation_group = "METALS_GOLD";
    } else if (symbol.size() == 6 && (symbol.find("USD") != std::string::npos || symbol.find("EUR") != std::string::npos || symbol.find("GBP") != std::string::npos)) {
        u.asset_class = AssetClass::FOREX;
        u.preferred_provider = BrokerProvider::METAAPI_MT5;
        u.benchmark_symbol = "EURUSD";
        u.correlation_group = "FX_USD_MAJORS";
    } else {
        u.asset_class = AssetClass::EQUITY;
        u.preferred_provider = BrokerProvider::ALPACA_PAPER;
        u.benchmark_symbol = "SPY";
        u.correlation_group = "US_TECH_BETA";
    }
    return u;
}

} // namespace algo
