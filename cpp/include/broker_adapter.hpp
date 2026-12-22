#pragma once

#include "models.hpp"
#include <memory>
#include <string>
#include <vector>

namespace algo {

class IBrokerAdapter {
public:
    virtual ~IBrokerAdapter() = default;
    virtual AccountSummary get_account() = 0;
    virtual std::vector<Position> get_positions() = 0;
    virtual std::vector<OrderResponse> get_orders(int limit = 50) = 0;
    virtual OrderResponse place_order(const OrderRequest& req) = 0;
    virtual bool close_position(const std::string& symbol, std::string& error_out) = 0;
};

std::unique_ptr<IBrokerAdapter> create_broker_adapter(const BrokerAccount& account);

} // namespace algo
