#pragma once
#include <cstdint>

namespace pme {

// Prices are whole ticks: 1 tick = $0.0001, so $1.00 = 10'000 ticks.
// Integers avoid floating point rounding when two prices are compared.
using Price = std::int32_t;
using Qty = std::int64_t;
using OrderId = std::uint32_t;

inline constexpr Price kMaxPrice = 10'000;

enum class Side : std::uint8_t { Buy, Sell };

struct Trade {
    OrderId maker;
    OrderId taker;
    Price price;  // always the resting (maker) order's price
    Qty qty;
    friend bool operator==(const Trade&, const Trade&) = default;
};

struct Level {
    Price price;
    Qty qty;
    friend bool operator==(const Level&, const Level&) = default;
};

}  // namespace pme
