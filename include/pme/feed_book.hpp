#pragma once
// Rebuilds the exchange's own book from Gemini depth updates.
// Each update says "this price now has this much"; quantity 0 removes it.
#include <map>
#include <optional>
#include <vector>

#include "pme/types.hpp"

namespace pme {

class FeedBook {
public:
    enum class Result { Applied, Stale, Gap };

    // The first frame after connecting with ?snapshot=-1 is the full book.
    Result apply(std::uint64_t first, std::uint64_t last, const std::vector<Level>& bids,
                 const std::vector<Level>& asks) {
        if (synced_) {
            if (last <= last_id_) return Result::Stale;
            if (first > last_id_ + 1) {  // missed an update: the book can't be trusted
                reset();
                return Result::Gap;
            }
        }
        for (const Level& l : bids) set(bids_, l);
        for (const Level& l : asks) set(asks_, l);
        last_id_ = last;
        synced_ = true;
        return Result::Applied;
    }

    void reset() {
        bids_.clear();
        asks_.clear();
        synced_ = false;
        last_id_ = 0;
    }

    bool synced() const { return synced_; }
    std::optional<Level> best_bid() const {
        if (bids_.empty()) return std::nullopt;
        return Level{bids_.begin()->first, bids_.begin()->second};
    }
    std::optional<Level> best_ask() const {
        if (asks_.empty()) return std::nullopt;
        return Level{asks_.begin()->first, asks_.begin()->second};
    }

private:
    template <class M>
    static void set(M& side, const Level& l) {
        if (l.qty == 0) side.erase(l.price);
        else side[l.price] = l.qty;
    }
    std::map<Price, Qty, std::greater<>> bids_;
    std::map<Price, Qty> asks_;
    std::uint64_t last_id_ = 0;
    bool synced_ = false;
};

}  // namespace pme
