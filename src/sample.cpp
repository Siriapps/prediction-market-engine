// Rebuilds the order book from a raw recording and prints one row every few
// seconds, in the format backtest reads.
//
//   sample recording.jsonl [seconds] > samples.csv
#include <cstdio>
#include <fstream>
#include <string>

#include "pme/feed_book.hpp"
#include "pme/feed_parser.hpp"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s recording.jsonl [seconds]\n", argv[0]);
        return 2;
    }
    std::ifstream in(argv[1]);
    if (!in) { std::fprintf(stderr, "could not open %s\n", argv[1]); return 2; }
    const double every = argc > 2 ? std::stod(argv[2]) : 5;

    pme::FeedBook book;
    pme::DepthUpdate update;
    std::string line, event;
    double spot = 0, next = 0;
    long updates = 0, gaps = 0;

    std::puts("event,time,spot,bid,bid_qty,ask,ask_qty");
    while (std::getline(in, line)) {
        // The recorder writes {"event":...} when it switches to a new market.
        if (line.rfind("{\"event\":\"", 0) == 0) {
            event = line.substr(10, line.find('"', 10) - 10);
            book.reset();
            continue;
        }
        const auto ns = pme::detail::field<std::uint64_t>(line, "E");
        if (!ns) continue;
        const double t = *ns / 1e9;
        if (pme::parse_depth(line, update)) {
            ++updates;
            if (book.apply(update.first, update.last, update.bids, update.asks) ==
                pme::FeedBook::Result::Gap)
                ++gaps;  // the recorder reconnects and sends a fresh snapshot
        } else if (line.find("\"s\":\"btcusd\"") != line.npos) {
            const auto b = pme::detail::field<double>(line, "b");
            const auto a = pme::detail::field<double>(line, "a");
            if (b && a) spot = (*b + *a) / 2;
        }
        if (t < next || spot == 0 || event.empty() || !book.synced()) continue;
        next = t + every;
        const auto bid = book.best_bid().value_or(pme::Level{0, 0});
        const auto ask = book.best_ask().value_or(pme::Level{0, 0});
        std::printf("%s,%.0f,%.2f,%.2f,%.2f,%.2f,%.2f\n", event.c_str(), t, spot,
                    bid.price / 1e4, bid.qty / 1e2, ask.price / 1e4, ask.qty / 1e2);
    }
    std::fprintf(stderr, "%ld depth updates, %ld gaps\n", updates, gaps);
}
