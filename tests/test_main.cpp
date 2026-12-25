// Plain asserts, no framework. Each CHECK prints the line that failed.
#include <cstdio>
#include <random>

#include "pme/feed_book.hpp"
#include "pme/feed_parser.hpp"
#include "pme/flat_book.hpp"
#include "pme/map_book.hpp"
#include "pme/paper.hpp"

using namespace pme;

static int failures = 0;
#define CHECK(x) \
    do { if (!(x)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

template <class Book>
void test_book() {
    std::vector<Trade> t;
    Book b;
    // Resting orders set the best prices and add up at a level.
    CHECK(b.add(1, Side::Sell, 5200, 10, t));
    CHECK(b.add(2, Side::Sell, 5200, 5, t));
    CHECK(b.add(3, Side::Sell, 5300, 20, t));
    CHECK(b.add(4, Side::Buy, 4800, 7, t));
    CHECK(t.empty());
    CHECK((b.best_ask() == Level{5200, 15}));
    CHECK((b.best_bid() == Level{4800, 7}));

    // Best price first, then oldest order first, at the resting price.
    CHECK(b.add(5, Side::Buy, 5300, 18, t));
    CHECK((t == std::vector<Trade>{{1, 5, 5200, 10}, {2, 5, 5200, 5}, {3, 5, 5300, 3}}));
    CHECK((b.best_ask() == Level{5300, 17}));

    // What doesn't fill rests on the book.
    t.clear();
    CHECK(b.add(6, Side::Sell, 4800, 9, t));
    CHECK((t == std::vector<Trade>{{4, 6, 4800, 7}}));
    CHECK((b.best_ask() == Level{4800, 2}));
    CHECK(!b.best_bid());

    // Cancels.
    CHECK(b.cancel(6));
    CHECK(!b.cancel(6));
    CHECK(!b.cancel(1));    // already filled
    CHECK(!b.cancel(999));  // never existed
    CHECK((b.best_ask() == Level{5300, 17}));
    CHECK(b.size() == 1);

    // Bad input is refused and changes nothing.
    CHECK(!b.add(3, Side::Buy, 100, 1, t));  // id still live
    CHECK(!b.add(7, Side::Buy, 0, 1, t));
    CHECK(!b.add(7, Side::Buy, kMaxPrice, 1, t));
    CHECK(!b.add(7, Side::Buy, 100, 0, t));
    CHECK(b.size() == 1);
}

// The main safety net: random orders go to both books, and they must agree on
// every trade and every best price.
void test_books_agree(unsigned seed, int steps) {
    std::mt19937 rng(seed);
    MapBook slow;
    FlatBook fast(16);
    std::vector<Trade> a, b;
    OrderId next = 0;
    for (int i = 0; i < steps; ++i) {
        a.clear();
        b.clear();
        if (rng() % 100 < 60 || next == 0) {
            const Side side = rng() % 2 ? Side::Buy : Side::Sell;
            // Mostly a tight band so orders cross, sometimes the full range.
            const Price p = rng() % 10 ? 4900 + static_cast<Price>(rng() % 200)
                                       : 1 + static_cast<Price>(rng() % (kMaxPrice - 1));
            const Qty q = 1 + rng() % 50;
            CHECK(slow.add(next, side, p, q, a) == fast.add(next, side, p, q, b));
            ++next;
        } else {
            const OrderId id = rng() % next;
            CHECK(slow.cancel(id) == fast.cancel(id));
        }
        CHECK(a == b);
        CHECK(slow.best_bid() == fast.best_bid());
        CHECK(slow.best_ask() == fast.best_ask());
        CHECK(slow.size() == fast.size());
        const auto bid = fast.best_bid(), ask = fast.best_ask();
        CHECK(!bid || !ask || bid->price < ask->price);
        if (failures) return;
    }
}

void test_feed() {
    // Same shape as a real frame, shortened.
    const char* snap = R"({"e":"depthUpdate","E":1798163677637973240,"s":"gemi-btc05m2612250155-up",)"
                       R"("U":100,"u":100,"b":[["0.9900","5.00"],["0.9800","119.37"]],"a":[]})";
    DepthUpdate d;
    CHECK(parse_depth(snap, d));
    CHECK(d.first == 100 && d.last == 100);
    CHECK((d.bids == std::vector<Level>{{9900, 500}, {9800, 11937}}));
    CHECK(d.asks.empty());
    CHECK(!parse_depth(R"({"id":"1","status":200})", d));
    CHECK(!parse_depth(R"({"e":"depthUpdate","U":1,"u":1,"b":[["0.99")", d));

    FeedBook f;
    CHECK(f.apply(100, 100, {{9900, 500}, {9800, 11937}}, {}) == FeedBook::Result::Applied);
    CHECK((f.best_bid() == Level{9900, 500}));
    CHECK(f.apply(101, 102, {{9900, 0}}, {{9950, 10}}) == FeedBook::Result::Applied);
    CHECK((f.best_bid() == Level{9800, 11937}));
    CHECK((f.best_ask() == Level{9950, 10}));
    CHECK(f.apply(101, 102, {{9800, 0}}, {}) == FeedBook::Result::Stale);
    CHECK((f.best_bid() == Level{9800, 11937}));
    // Gemini starts a frame at the id the last one ended on. That is not a gap.
    CHECK(f.apply(102, 105, {}, {{9950, 20}}) == FeedBook::Result::Applied);
    CHECK((f.best_ask() == Level{9950, 20}));
    CHECK(f.apply(110, 111, {}, {}) == FeedBook::Result::Gap);
    CHECK(!f.synced() && !f.best_bid());
}

bool near(double a, double b, double eps = 1e-9) { return std::abs(a - b) < eps; }

void test_model_and_account() {
    CHECK(near(prob_up(100, 100, 0.001, 60), 0.5));
    CHECK(prob_up(101, 100, 0.001, 60) > 0.85);
    CHECK(near(prob_up(101, 100, 0.001, 60) + prob_up(100, 101, 0.001, 60), 1.0));
    CHECK(prob_up(100, 100, 0.001, 0) == 1.0);  // a tie resolves to Up
    CHECK(prob_up(99.9, 100, 0.001, 0) == 0.0);
    CHECK(near(taker_fee(100, 0.40), 1.68));    // example on Gemini's fee page

    PaperAccount acc({.min_edge = 0.03, .max_position = 25, .clip = 10});
    CHECK(acc.consider(0.52, 0.49, 50, 0.50, 50) == 0);  // edge smaller than the fee
    CHECK(acc.consider(0.70, 0.49, 50, 0.50, 4) == 4);   // only what is displayed
    CHECK(acc.consider(0.70, 0.49, 50, 0.50, 50) == 10);
    CHECK(acc.consider(0.70, 0.49, 50, 0.50, 50) == 10);
    CHECK(acc.consider(0.70, 0.49, 50, 0.50, 50) == 1);  // position limit
    CHECK(acc.consider(0.70, 0.49, 50, 0.50, 50) == 0);
    const double fees = taker_fee(25, 0.50);
    CHECK(near(acc.cash(), -12.5 - fees));
    acc.settle(true);
    CHECK(near(acc.cash(), 12.5 - fees));

    PaperAccount shorted;
    CHECK(shorted.consider(0.30, 0.50, 50, 0.51, 50) == -10);
    shorted.settle(false);
    CHECK(near(shorted.cash(), 5.0 - taker_fee(10, 0.50)));
}

int main() {
    test_book<MapBook>();
    test_book<FlatBook>();
    for (unsigned seed = 1; seed <= 10; ++seed) test_books_agree(seed, 200'000);
    test_feed();
    test_model_and_account();
    std::puts(failures ? "FAILED" : "all tests passed");
    return failures != 0;
}
