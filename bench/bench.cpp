// Replays the same orders through both books and reports time per operation.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

#include "pme/flat_book.hpp"
#include "pme/map_book.hpp"

using namespace pme;
using Clock = std::chrono::steady_clock;

struct Op { bool cancel; OrderId id; Side side; Price price; Qty qty; };

// 55% new orders, 45% cancels of a recent order, prices in whole cents around
// a mid price that drifts.
std::vector<Op> make_ops(std::size_t n) {
    std::mt19937_64 rng(7);
    std::normal_distribution<double> offset(0, 6), drift(0, 0.02);
    std::vector<Op> ops;
    ops.reserve(n);
    double mid = 50;
    OrderId next = 0;
    while (ops.size() < n) {
        mid = std::clamp(mid + drift(rng), 20.0, 80.0);
        if (next == 0 || rng() % 100 < 55) {
            const Side side = rng() % 2 ? Side::Buy : Side::Sell;
            const double away = std::abs(offset(rng)) - 1;  // a few orders cross
            const double cents = side == Side::Buy ? mid - away : mid + away;
            const Price p = std::clamp<Price>(static_cast<Price>(std::lround(cents)), 1, 99) * 100;
            ops.push_back({false, next++, side, p, static_cast<Qty>(1 + rng() % 100)});
        } else {
            const OrderId back = static_cast<OrderId>(rng() % std::min<OrderId>(next, 5000));
            ops.push_back({true, next - 1 - back, Side::Buy, 0, 0});
        }
    }
    return ops;
}

template <class Book>
void apply(Book& book, const Op& op, std::vector<Trade>& trades) {
    if (op.cancel) book.cancel(op.id);
    else book.add(op.id, op.side, op.price, op.qty, trades);
}

template <class Make>
void run(const char* name, const std::vector<Op>& ops, Make make) {
    std::vector<Trade> trades;
    trades.reserve(1024);
    std::vector<double> rates;
    std::size_t traded = 0;
    for (int rep = 0; rep < 5; ++rep) {
        auto book = make();
        traded = 0;
        const auto start = Clock::now();
        for (const Op& op : ops) {
            trades.clear();
            apply(book, op, trades);
            traded += trades.size();
        }
        rates.push_back(ops.size() / std::chrono::duration<double>(Clock::now() - start).count());
    }
    std::sort(rates.begin(), rates.end());

    // Separate pass for latency, so the timer calls don't slow the first number.
    auto book = make();
    std::vector<std::uint32_t> ns;
    ns.reserve(ops.size());
    for (const Op& op : ops) {
        trades.clear();
        const auto t0 = Clock::now();
        apply(book, op, trades);
        ns.push_back(static_cast<std::uint32_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t0).count()));
    }
    std::sort(ns.begin(), ns.end());
    const auto pct = [&](double p) { return ns[static_cast<std::size_t>(p * (ns.size() - 1))]; };
    std::printf("%-9s %6.1f M ops/s   p50 %4u ns   p99 %4u ns   p99.9 %5u ns   (%zu trades)\n", name,
                rates[2] / 1e6, pct(.50), pct(.99), pct(.999), traded);
}

int main() {
    const auto ops = make_ops(5'000'000);
    std::printf("%zu operations, median of 5 runs. Latency includes the timer itself.\n", ops.size());
    run("MapBook", ops, [] { return MapBook{}; });
    run("FlatBook", ops, [&] { return FlatBook{ops.size()}; });
}
