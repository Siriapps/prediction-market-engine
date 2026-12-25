#pragma once
// Paper account. Nothing here can place a real order.
#include <algorithm>
#include <cmath>

#include "pme/model.hpp"
#include "pme/types.hpp"

namespace pme {

struct Limits {
    double min_edge = 0.03;     // required gap between model and price, after fees
    double max_position = 100;  // contracts, long or short
    double clip = 10;           // contracts per trade
};

class PaperAccount {
public:
    explicit PaperAccount(Limits limits = {}) : limits_(limits) {}

    // Buys or sells at the displayed price if the edge beats the fee. Returns
    // the signed quantity traded. Never takes more than is displayed.
    double consider(double fair, double bid, double bid_qty, double ask, double ask_qty) {
        const double buy_edge = fair - ask - taker_fee(1, ask);
        if (ask_qty > 0 && buy_edge >= limits_.min_edge)
            return trade(std::min({limits_.clip, ask_qty, limits_.max_position - position_}), ask);
        const double sell_edge = bid - fair - taker_fee(1, bid);
        if (bid_qty > 0 && sell_edge >= limits_.min_edge)
            return trade(-std::min({limits_.clip, bid_qty, limits_.max_position + position_}), bid);
        return 0;
    }

    // Contracts pay $1 if the event happened and $0 if not.
    void settle(bool happened) {
        cash_ += position_ * (happened ? 1.0 : 0.0);
        position_ = 0;
    }

    double position() const { return position_; }
    double cash() const { return cash_; }
    double fees() const { return fees_; }
    int trades() const { return trades_; }

private:
    double trade(double qty, double price) {
        if (qty == 0) return 0;
        const double fee = taker_fee(std::abs(qty), price);
        cash_ -= qty * price + fee;
        fees_ += fee;
        position_ += qty;
        ++trades_;
        return qty;
    }
    Limits limits_;
    double position_ = 0, cash_ = 0, fees_ = 0;
    int trades_ = 0;
};

}  // namespace pme
