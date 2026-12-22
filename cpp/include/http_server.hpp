#pragma once

#include "account_manager.hpp"
#include "risk_manager.hpp"
#include "scanner.hpp"
#include "telemetry_ledger.hpp"
#include "universe.hpp"
#include <atomic>
#include <string>

namespace algo {

class HttpServer {
public:
    HttpServer(AccountManager& accounts, RiskManager& risk, TelemetryLedger& ledger, MarketUniverse& universe, TopChartsScanner& scanner, int port = 8080);
    ~HttpServer();

    bool start();
    void stop();

private:
    AccountManager& accounts_;
    RiskManager& risk_;
    TelemetryLedger& ledger_;
    MarketUniverse& universe_;
    TopChartsScanner& scanner_;
    int port_;
    int server_fd_ = -1;
    std::atomic<bool> running_{false};

    void handle_client(int client_fd);
    std::string route_request(const std::string& method, const std::string& path, const std::string& body, int& status_code);
};

} // namespace algo
