#pragma once
// Fair value for "BTC up or down" contracts, plus the exchange fee.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pme {

inline double normal_cdf(double x) { return 0.5 * std::erfc(-x / std::sqrt(2.0)); }

// Chance that spot finishes at or above the strike, if log returns are normal
// with volatility `vol` (per square root second) and no drift.
inline double prob_up(double spot, double strike, double vol, double seconds_left) {
    if (seconds_left <= 0 || vol <= 0) return spot >= strike ? 1.0 : 0.0;
    return normal_cdf(std::log(spot / strike) / (vol * std::sqrt(seconds_left)));
}

// Gemini Predictions taker fee: rate * contracts * price * (1 - price).
// 0.07 is the published taker rate as of Dec 2026.
inline double taker_fee(double contracts, double price, double rate = 0.07) {
    return rate * contracts * price * (1.0 - price);
}

// Running volatility estimate that weights recent moves more. Prices are
// sampled at least a second apart, because tick-by-tick quotes bounce between
// bid and ask and would make volatility look too high.
class VolEstimator {
public:
    explicit VolEstimator(double half_life_s = 120) : half_life_(half_life_s) {}

    void update(double t, double price) {
        if (last_t_ < 0) { last_t_ = t; last_p_ = price; return; }
        const double dt = t - last_t_;
        if (dt < 1.0) return;
        const double r = std::log(price / last_p_);
        const double keep = std::exp2(-dt / half_life_);
        num_ = keep * num_ + r * r;
        den_ = keep * den_ + dt;
        last_t_ = t;
        last_p_ = price;
        ++samples_;
    }
    bool ready() const { return samples_ >= 30 && num_ > 0; }
    double per_sqrt_second() const { return std::sqrt(num_ / den_); }

private:
    double half_life_, num_ = 0, den_ = 0, last_t_ = -1, last_p_ = 0;
    int samples_ = 0;
};

}  // namespace pme
