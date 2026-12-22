#include "account_manager.hpp"
#include "json_min.hpp"
#include "vault.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace algo {

namespace {

std::string generate_id() {
    auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    return "acc_" + std::to_string(now);
}

std::string default_passphrase() {
    const char* env_key = std::getenv("ALGO_VAULT_KEY");
    if (env_key && *env_key) return std::string(env_key);
    return "local-algo-terminal-vault-key-v1";
}

} // namespace

AccountManager::AccountManager(std::string storage_path, std::string vault_passphrase)
    : storage_path_(std::move(storage_path)),
      vault_passphrase_(vault_passphrase.empty() ? default_passphrase() : std::move(vault_passphrase)) {
    load();
}

bool AccountManager::load() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ifstream in(storage_path_);
    if (!in.is_open()) return false;

    std::ostringstream ss;
    ss << in.rdbuf();
    std::string content = ss.str();

    std::string json_text;
    if (content.rfind("VAULT1:", 0) == 0) {
        if (!LocalVault::decrypt(content, vault_passphrase_, json_text)) {
            return false;
        }
    } else {
        json_text = content;
    }

    try {
        auto root = json::parse(json_text);
        accounts_.clear();
        active_id_ = root.get("activeId").as_string();
        for (const auto& item : root.get("accounts").as_array()) {
            BrokerAccount acc;
            acc.id = item.get("id").as_string();
            acc.label = item.get("label").as_string();
            acc.is_live = item.get("isLive").as_bool(false);
            acc.provider = provider_from_string(item.get("provider").as_string("ALPACA_PAPER"), acc.is_live);
            acc.api_key = item.get("apiKey").as_string();
            acc.api_secret = item.get("apiSecret").as_string();
            acc.account_id = item.get("accountId").as_string();
            acc.base_url = item.get("baseUrl").as_string();
            if (!acc.id.empty()) {
                accounts_.push_back(std::move(acc));
            }
        }
        if (active_id_.empty() && !accounts_.empty()) {
            active_id_ = accounts_.front().id;
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool AccountManager::save() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return save_unlocked();
}

bool AccountManager::save_unlocked() const {
    json::Array arr;
    for (const auto& acc : accounts_) {
        json::Value obj(json::Object{});
        obj["id"] = acc.id;
        obj["label"] = acc.label;
        obj["provider"] = provider_to_string(acc.provider);
        obj["isLive"] = acc.is_live;
        obj["apiKey"] = acc.api_key;
        obj["apiSecret"] = acc.api_secret;
        obj["accountId"] = acc.account_id;
        obj["baseUrl"] = acc.base_url;
        arr.push_back(std::move(obj));
    }
    json::Value root(json::Object{});
    root["activeId"] = active_id_;
    root["accounts"] = arr;

    std::string encrypted = LocalVault::encrypt(root.dump(), vault_passphrase_);
    if (encrypted.empty()) return false;

    std::ofstream out(storage_path_, std::ios::trunc);
    if (!out.is_open()) return false;
    out << encrypted;
    return true;
}

std::vector<BrokerAccount> AccountManager::list_accounts() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return accounts_;
}

std::optional<BrokerAccount> AccountManager::get_account(const std::string& id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& acc : accounts_) {
        if (acc.id == id) return acc;
    }
    return std::nullopt;
}

std::optional<BrokerAccount> AccountManager::get_active_account() const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& acc : accounts_) {
        if (acc.id == active_id_) return acc;
    }
    if (!accounts_.empty()) return accounts_.front();
    return std::nullopt;
}

std::string AccountManager::active_account_id() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return active_id_;
}

BrokerAccount AccountManager::upsert_account(BrokerAccount account) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (account.id.empty()) {
        account.id = generate_id();
    }
    bool updated = false;
    for (auto& existing : accounts_) {
        if (existing.id == account.id) {
            existing = account;
            updated = true;
            break;
        }
    }
    if (!updated) {
        accounts_.push_back(account);
    }
    if (active_id_.empty()) {
        active_id_ = account.id;
    }
    save_unlocked();
    return account;
}

bool AccountManager::set_active_account(const std::string& id) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& acc : accounts_) {
        if (acc.id == id) {
            active_id_ = id;
            save_unlocked();
            return true;
        }
    }
    return false;
}

bool AccountManager::remove_account(const std::string& id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::remove_if(accounts_.begin(), accounts_.end(), [&](const BrokerAccount& a) {
        return a.id == id;
    });
    if (it == accounts_.end()) return false;
    accounts_.erase(it, accounts_.end());
    if (active_id_ == id) {
        active_id_ = accounts_.empty() ? "" : accounts_.front().id;
    }
    save_unlocked();
    return true;
}

} // namespace algo
