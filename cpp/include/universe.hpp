#pragma once

#include "ibroker.hpp"
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace algo {

enum class AssetClass {
    INDEX_ETF,
    INDEX_CFD,
    EQUITY,
    COMMODITY,
    FOREX,
    CRYPTO,
    CRYPTO_EQUITY,
    FIXED_INCOME
};

inline std::string asset_class_to_string(AssetClass ac) {
    switch (ac) {
        case AssetClass::INDEX_ETF:     return "INDEX_ETF";
        case AssetClass::INDEX_CFD:     return "INDEX_CFD";
        case AssetClass::EQUITY:        return "EQUITY";
        case AssetClass::COMMODITY:     return "COMMODITY";
        case AssetClass::FOREX:         return "FOREX";
        case AssetClass::CRYPTO:        return "CRYPTO";
        case AssetClass::CRYPTO_EQUITY: return "CRYPTO_EQUITY";
        case AssetClass::FIXED_INCOME:  return "FIXED_INCOME";
    }
    return "EQUITY";
}

inline AssetClass asset_class_from_string(const std::string& s) {
    if (s == "INDEX_ETF") return AssetClass::INDEX_ETF;
    if (s == "INDEX_CFD") return AssetClass::INDEX_CFD;
    if (s == "COMMODITY") return AssetClass::COMMODITY;
    if (s == "FOREX") return AssetClass::FOREX;
    if (s == "CRYPTO") return AssetClass::CRYPTO;
    if (s == "CRYPTO_EQUITY") return AssetClass::CRYPTO_EQUITY;
    if (s == "FIXED_INCOME") return AssetClass::FIXED_INCOME;
    return AssetClass::EQUITY;
}

enum class ScanTier {
    TIER_1_60S = 1,
    TIER_2_5M = 2,
    TIER_3_15M = 3
};

struct UniverseSymbol {
    std::string symbol;
    std::string name;
    AssetClass asset_class = AssetClass::EQUITY;
    BrokerProvider preferred_provider = BrokerProvider::ALPACA_PAPER;
    std::string benchmark_symbol = "SPY";
    std::string correlation_group = "US_EQUITIES";
    ScanTier tier = ScanTier::TIER_2_5M;
    bool enabled = true;
};

class MarketUniverse {
public:
    explicit MarketUniverse(std::string storage_path = "universe.json");

    bool load();
    bool save() const;

    std::vector<UniverseSymbol> list_all() const;
    std::vector<UniverseSymbol> list_enabled() const;
    std::vector<UniverseSymbol> get_due_symbols(int tick_count) const;
    std::optional<UniverseSymbol> find(const std::string& symbol) const;

    bool toggle_symbol(const std::string& symbol, bool enabled);
    void upsert_symbol(const UniverseSymbol& entry);

    static UniverseSymbol classify_symbol(const std::string& symbol);

private:
    std::string storage_path_;
    mutable std::mutex mutex_;
    std::vector<UniverseSymbol> symbols_;

    void seed_defaults();
    bool save_unlocked() const;
};

} // namespace algo
