#pragma once
// Version 1: the simple, obviously correct order book.
// Ordered maps of price -> queue of orders. Kept as the reference that the
// faster FlatBook is tested against.
#include <algorithm>
#include <list>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

#include "pme/types.hpp"

namespace pme {

class MapBook {
public:
    // Matches what it can, then rests the remainder. False if the order is invalid.
    bool add(OrderId id, Side side, Price price, Qty qty, std::vector<Trade>& out) {
        if (qty <= 0 || price <= 0 || price >= kMaxPrice || index_.count(id)) return false;
        if (side == Side::Buy)
            match(asks_, [&](Price p) { return p <= price; }, id, qty, out);
        else
            match(bids_, [&](Price p) { return p >= price; }, id, qty, out);
        if (qty > 0) {
            auto& queue = side == Side::Buy ? bids_[price] : asks_[price];
            queue.push_back({id, qty});
            index_[id] = {side, price, std::prev(queue.end())};
        }
        return true;
    }

    bool cancel(OrderId id) {
        auto it = index_.find(id);
        if (it == index_.end()) return false;
        const auto [side, price, pos] = it->second;
        if (side == Side::Buy) erase(bids_, price, pos);
        else erase(asks_, price, pos);
        index_.erase(it);
        return true;
    }

    std::optional<Level> best_bid() const { return best(bids_); }
    std::optional<Level> best_ask() const { return best(asks_); }
    std::size_t size() const { return index_.size(); }

private:
    struct Order { OrderId id; Qty qty; };
    using Queue = std::list<Order>;
    struct Where { Side side; Price price; Queue::iterator pos; };

    template <class Levels, class Crosses>
    void match(Levels& levels, Crosses crosses, OrderId taker, Qty& qty, std::vector<Trade>& out) {
        while (qty > 0 && !levels.empty() && crosses(levels.begin()->first)) {
            auto level = levels.begin();
            Queue& queue = level->second;
            while (qty > 0 && !queue.empty()) {
                Order& maker = queue.front();
                const Qty fill = std::min(qty, maker.qty);
                out.push_back({maker.id, taker, level->first, fill});
                qty -= fill;
                maker.qty -= fill;
                if (maker.qty == 0) {
                    index_.erase(maker.id);
                    queue.pop_front();
                }
            }
            if (queue.empty()) levels.erase(level);
        }
    }

    template <class Levels>
    static void erase(Levels& levels, Price price, Queue::iterator pos) {
        auto level = levels.find(price);
        level->second.erase(pos);
        if (level->second.empty()) levels.erase(level);
    }

    template <class Levels>
    static std::optional<Level> best(const Levels& levels) {
        if (levels.empty()) return std::nullopt;
        Qty total = 0;
        for (const Order& o : levels.begin()->second) total += o.qty;
        return Level{levels.begin()->first, total};
    }

    std::map<Price, Queue, std::greater<>> bids_;
    std::map<Price, Queue> asks_;
    std::unordered_map<OrderId, Where> index_;
};

}  // namespace pme
