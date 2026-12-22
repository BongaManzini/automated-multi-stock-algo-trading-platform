#pragma once

#include <mutex>
#include <string>
#include <vector>

namespace algo {

struct AuditRecord {
    std::string timestamp;
    std::string event_type; // "ORDER_APPROVED", "ORDER_BLOCKED", "SIGNAL_EMITTED", "KILL_SWITCH"
    std::string symbol;
    std::string wallet_id;
    std::string status;
    double quantity = 0.0;
    double friction_ratio = 0.0;
    std::string reason;
};

class TelemetryLedger {
public:
    explicit TelemetryLedger(std::string log_path = "telemetry_audit.jsonl");

    void record(const AuditRecord& entry);
    std::vector<AuditRecord> recent(size_t limit = 50) const;

private:
    std::string log_path_;
    mutable std::mutex mutex_;
    std::vector<AuditRecord> in_memory_;
};

} // namespace algo
