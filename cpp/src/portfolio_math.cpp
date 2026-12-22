#include "portfolio_math.hpp"

#include <cmath>

namespace algo {

double PortfolioMath::compute_npv(double initial_outlay, const std::vector<double>& cash_flows, double discount_rate) {
    double pv = 0.0;
    for (size_t t = 0; t < cash_flows.size(); ++t) {
        pv += cash_flows[t] / std::pow(1.0 + discount_rate, static_cast<double>(t + 1));
    }
    return pv - initial_outlay;
}

FixedIncomeMetrics PortfolioMath::analyze_bond(
    double face_value,
    double coupon_rate,
    double ytm,
    int years_to_maturity,
    int payments_per_year,
    double rate_shift_bps
) {
    FixedIncomeMetrics out;
    if (face_value <= 0.0 || years_to_maturity <= 0 || payments_per_year <= 0) return out;

    int n = years_to_maturity * payments_per_year;
    double c = (face_value * coupon_rate) / payments_per_year;
    double r = ytm / payments_per_year;

    double price = 0.0;
    double weighted_t = 0.0;
    double conv_sum = 0.0;

    for (int i = 1; i <= n; ++i) {
        double cf = (i == n) ? (c + face_value) : c;
        double df = std::pow(1.0 + r, static_cast<double>(i));
        double pv = cf / df;
        double t_years = static_cast<double>(i) / payments_per_year;
        price += pv;
        weighted_t += t_years * pv;
        conv_sum += pv * i * (i + 1);
    }

    if (price <= 0.0) return out;

    out.macaulay_duration = weighted_t / price;
    out.modified_duration = out.macaulay_duration / (1.0 + r);
    out.convexity = conv_sum / (price * std::pow(1.0 + r, 2.0) * payments_per_year * payments_per_year);
    out.dv01 = price * out.modified_duration * 0.0001;

    double dy = rate_shift_bps / 10000.0;
    out.estimated_price_change_pct = (-out.modified_duration * dy + 0.5 * out.convexity * dy * dy) * 100.0;
    return out;
}

} // namespace algo
