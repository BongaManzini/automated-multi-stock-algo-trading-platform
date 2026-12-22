#pragma once

#include <vector>

namespace algo {

struct FixedIncomeMetrics {
    double macaulay_duration = 0.0;
    double modified_duration = 0.0;
    double convexity = 0.0;
    double dv01 = 0.0;
    double estimated_price_change_pct = 0.0;
};

class PortfolioMath {
public:
    static double compute_npv(double initial_outlay, const std::vector<double>& cash_flows, double discount_rate);

    static FixedIncomeMetrics analyze_bond(
        double face_value,
        double coupon_rate,
        double ytm,
        int years_to_maturity,
        int payments_per_year = 2,
        double rate_shift_bps = 100.0
    );
};

} // namespace algo
