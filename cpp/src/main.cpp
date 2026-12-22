#include "account_manager.hpp"
#include "http_server.hpp"
#include "risk_manager.hpp"
#include "telemetry_ledger.hpp"
#include "universe.hpp"
#include <csignal>
#include <iostream>
#include <string>

namespace {
algo::HttpServer* g_server = nullptr;

void signal_handler(int) {
    if (g_server) g_server->stop();
}
} // namespace

int main(int argc, char** argv) {
    int port = 8080;
    std::string accounts_file = "accounts.vault";
    std::string telemetry_file = "telemetry_audit.jsonl";
    std::string universe_file = "universe.json";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            port = std::stoi(argv[++i]);
        } else if (arg == "--accounts" && i + 1 < argc) {
            accounts_file = argv[++i];
        } else if (arg == "--telemetry" && i + 1 < argc) {
            telemetry_file = argv[++i];
        } else if (arg == "--universe" && i + 1 < argc) {
            universe_file = argv[++i];
        }
    }

    algo::AccountManager manager(accounts_file);
    algo::RiskManager risk;
    algo::TelemetryLedger ledger(telemetry_file);
    algo::MarketUniverse universe(universe_file);
    algo::TopChartsScanner scanner(manager, risk, ledger, universe);
    scanner.start(60); // Autonomous tiered background scanner loop every 60s

    algo::HttpServer server(manager, risk, ledger, universe, scanner, port);
    g_server = &server;

    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    if (!server.start()) {
        scanner.stop();
        std::cerr << "Failed to start AlgoEngine HTTP server on port " << port << std::endl;
        return 1;
    }
    scanner.stop();
    return 0;
}
