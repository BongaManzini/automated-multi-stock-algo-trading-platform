#pragma once

#include "ibroker.hpp"
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace algo {

class AccountManager {
public:
    explicit AccountManager(std::string storage_path = "accounts.vault", std::string vault_passphrase = "");

    bool load();
    bool save() const;

    std::vector<BrokerAccount> list_accounts() const;
    std::optional<BrokerAccount> get_account(const std::string& id) const;
    std::optional<BrokerAccount> get_active_account() const;
    std::string active_account_id() const;

    BrokerAccount upsert_account(BrokerAccount account);
    bool set_active_account(const std::string& id);
    bool remove_account(const std::string& id);

private:
    std::string storage_path_;
    std::string vault_passphrase_;
    mutable std::mutex mutex_;
    std::vector<BrokerAccount> accounts_;
    std::string active_id_;

    bool save_unlocked() const;
};

} // namespace algo
