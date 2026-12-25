#pragma once
// Version 2: same behaviour as MapBook, laid out for speed.
//
// A prediction market price is always between $0 and $1, so every possible
// price fits in one array. That removes the tree lookup. Two more changes:
//   * orders live in one pre-sized vector and link to each other by index, so
//     adding an order does not call the allocator;
//   * a two-level bitmap marks which prices have orders, so finding the next
//     best price is a few bit operations instead of a scan.
#include <algorithm>
#include <array>
#include <bit>
#include <optional>
#include <vector>

#include "pme/types.hpp"

namespace pme {

class PriceBitmap {
public:
    void set(Price p) {
        words_[p >> 6] |= 1ull << (p & 63);
        summary_[p >> 12] |= 1ull << ((p >> 6) & 63);
    }
    void clear(Price p) {
        words_[p >> 6] &= ~(1ull << (p & 63));
        if (words_[p >> 6] == 0) summary_[p >> 12] &= ~(1ull << ((p >> 6) & 63));
    }
    Price lowest() const {
        for (int s = 0; s < kSummary; ++s)
            if (summary_[s]) {
                const int w = s * 64 + std::countr_zero(summary_[s]);
                return w * 64 + std::countr_zero(words_[w]);
            }
        return -1;
    }
    Price highest() const {
        for (int s = kSummary - 1; s >= 0; --s)
            if (summary_[s]) {
                const int w = s * 64 + 63 - std::countl_zero(summary_[s]);
                return w * 64 + 63 - std::countl_zero(words_[w]);
            }
        return -1;
    }

private:
    static constexpr int kWords = kMaxPrice / 64 + 1;
    static constexpr int kSummary = kWords / 64 + 1;
    std::array<std::uint64_t, kWords> words_{};
    std::array<std::uint64_t, kSummary> summary_{};
};

class FlatBook {
public:
    // Order ids index straight into the vector, so ids should be dense from 0.
    explicit FlatBook(std::size_t expected_orders = 1 << 16)
        : bids_(kMaxPrice + 1), asks_(kMaxPrice + 1) {
        orders_.resize(expected_orders);
    }

    bool add(OrderId id, Side side, Price price, Qty qty, std::vector<Trade>& out) {
        if (qty <= 0 || price <= 0 || price >= kMaxPrice || id == kNone) return false;
        if (id >= orders_.size()) orders_.resize(std::max<std::size_t>(id + 1ull, orders_.size() * 2));
        if (orders_[id].qty > 0) return false;

        if (side == Side::Buy) {
            while (qty > 0 && best_ask_ != -1 && best_ask_ <= price) {
                fill_level(asks_[best_ask_], best_ask_, id, qty, out);
                if (asks_[best_ask_].qty == 0) {
                    ask_bits_.clear(best_ask_);
                    best_ask_ = ask_bits_.lowest();
                }
            }
        } else {
            while (qty > 0 && best_bid_ != -1 && best_bid_ >= price) {
                fill_level(bids_[best_bid_], best_bid_, id, qty, out);
                if (bids_[best_bid_].qty == 0) {
                    bid_bits_.clear(best_bid_);
                    best_bid_ = bid_bits_.highest();
                }
            }
        }
        if (qty > 0) rest(id, side, price, qty);
        return true;
    }

    bool cancel(OrderId id) {
        if (id >= orders_.size() || orders_[id].qty == 0) return false;
        Order& o = orders_[id];
        Queue& q = o.side == Side::Buy ? bids_[o.price] : asks_[o.price];
        (o.prev == kNone ? q.head : orders_[o.prev].next) = o.next;
        (o.next == kNone ? q.tail : orders_[o.next].prev) = o.prev;
        q.qty -= o.qty;
        o.qty = 0;
        --live_;
        if (q.qty == 0) {
            if (o.side == Side::Buy) {
                bid_bits_.clear(o.price);
                if (o.price == best_bid_) best_bid_ = bid_bits_.highest();
            } else {
                ask_bits_.clear(o.price);
                if (o.price == best_ask_) best_ask_ = ask_bits_.lowest();
            }
        }
        return true;
    }

    std::optional<Level> best_bid() const {
        if (best_bid_ == -1) return std::nullopt;
        return Level{best_bid_, bids_[best_bid_].qty};
    }
    std::optional<Level> best_ask() const {
        if (best_ask_ == -1) return std::nullopt;
        return Level{best_ask_, asks_[best_ask_].qty};
    }
    std::size_t size() const { return live_; }

private:
    static constexpr OrderId kNone = 0xFFFFFFFF;
    struct Order {
        Qty qty = 0;  // 0 means "not resting in the book"
        OrderId prev = kNone, next = kNone;
        Price price = 0;
        Side side = Side::Buy;
    };
    struct Queue {
        Qty qty = 0;
        OrderId head = kNone, tail = kNone;
    };

    void fill_level(Queue& q, Price price, OrderId taker, Qty& qty, std::vector<Trade>& out) {
        while (qty > 0 && q.head != kNone) {
            Order& maker = orders_[q.head];
            const Qty fill = std::min(qty, maker.qty);
            out.push_back({q.head, taker, price, fill});
            qty -= fill;
            maker.qty -= fill;
            q.qty -= fill;
            if (maker.qty == 0) {
                q.head = maker.next;
                if (q.head == kNone) q.tail = kNone;
                else orders_[q.head].prev = kNone;
                --live_;
            }
        }
    }

    void rest(OrderId id, Side side, Price price, Qty qty) {
        Queue& q = side == Side::Buy ? bids_[price] : asks_[price];
        orders_[id] = {qty, q.tail, kNone, price, side};
        (q.tail == kNone ? q.head : orders_[q.tail].next) = id;
        q.tail = id;
        q.qty += qty;
        ++live_;
        if (side == Side::Buy) {
            bid_bits_.set(price);
            best_bid_ = std::max(best_bid_, price);
        } else {
            ask_bits_.set(price);
            if (best_ask_ == -1 || price < best_ask_) best_ask_ = price;
        }
    }

    std::vector<Queue> bids_, asks_;
    std::vector<Order> orders_;
    PriceBitmap bid_bits_, ask_bits_;
    Price best_bid_ = -1, best_ask_ = -1;
    std::size_t live_ = 0;
};

}  // namespace pme
