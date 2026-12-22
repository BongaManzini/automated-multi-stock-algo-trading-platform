#include "telemetry_ledger.hpp"
#include "json_min.hpp"

#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace algo {

namespace {

std::string utc_now_iso() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm_utc{};
    gmtime_r(&t, &tm_utc);
    std::ostringstream oss;
    oss << std::put_time(&tm_utc, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

} // namespace

TelemetryLedger::TelemetryLedger(std::string log_path)
    : log_path_(std::move(log_path)) {}

void TelemetryLedger::record(const AuditRecord& entry) {
    AuditRecord rec = entry;
    if (rec.timestamp.empty()) rec.timestamp = utc_now_iso();

    json::Value obj(json::Object{});
    obj["timestamp"] = rec.timestamp;
    obj["eventType"] = rec.event_type;
    obj["symbol"] = rec.symbol;
    obj["walletId"] = rec.wallet_id;
    obj["status"] = rec.status;
    obj["quantity"] = rec.quantity;
    obj["frictionRatio"] = rec.friction_ratio;
    obj["reason"] = rec.reason;

    std::lock_guard<std::mutex> lock(mutex_);
    in_memory_.push_back(rec);
    if (in_memory_.size() > 500) {
        in_memory_.erase(in_memory_.begin());
    }

    std::ofstream out(log_path_, std::ios::app);
    if (out.is_open()) {
        out << obj.dump() << "\n";
        out.flush();
    }
}

std::vector<AuditRecord> TelemetryLedger::recent(size_t limit) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (in_memory_.size() <= limit) {
        return std::vector<AuditRecord>(in_memory_.rbegin(), in_memory_.rend());
    }
    return std::vector<AuditRecord>(in_memory_.rbegin(), in_memory_.rbegin() + static_cast<long>(limit));
}

} // namespace algo
