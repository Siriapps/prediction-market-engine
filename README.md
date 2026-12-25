# Prediction Market Engine

A C++20 order book and paper trading simulator for Gemini's 5 minute "Bitcoin up or down" markets. It uses public market data only and cannot place a real order.

## What it does

1. **Order book.** Matches buyers and sellers by best price, then by who came first.
2. **Live feed.** Rebuilds Gemini's book from its depth updates and detects missed messages.
3. **Fair value.** Estimates the chance Bitcoin finishes at or above the starting price, from the current price, recent volatility and time left.
4. **Paper trading.** Trades only when the gap between the estimate and the market beats the fee, with a position limit.
5. **Scoring.** Compares the model's Brier score with the market's own price, so "it made money" is not the only test.

## Making the book fast

Version 1 (`map_book.hpp`) keeps prices in a tree and orders in linked lists. It is easy to check but spends its time on memory allocation and pointer chasing.

Version 2 (`flat_book.hpp`) uses the fact that these prices are always between $0 and $1:

- one array slot per possible price, so there is no tree to search
- orders in one pre-sized block of memory, so adding one does not allocate
- a bitmap of non-empty prices, so the next best price is a few bit operations away

| 5 million operations | Throughput | Median | p99 |
|---|---|---|---|
| Version 1 | 5.4 to 6.3 M/s | 131 to 171 ns | 1.3 to 1.6 us |
| Version 2 | 28 to 35 M/s | 48 to 59 ns | 0.44 to 0.47 us |

Range over three runs on one 2.1 GHz Intel Xeon cloud core, GCC 13. The orders are synthetic: 55% new, 45% cancels. Timings include the clock call. Run `build/bench` for your own numbers.

**How we know version 2 is right:** the tests send 2 million random operations to both versions and require every trade and every best price to match. CI repeats this with address and undefined behaviour sanitizers.

## Run it

```
cmake -B build && cmake --build build -j
ctest --test-dir build
build/bench

pip install websockets
python tools/record.py --minutes 120 --out data
build/sample data/recording.jsonl > data/samples.csv
build/backtest data/markets.csv data/samples.csv
```

## Results so far

Not enough data yet to say whether the model beats the market. Each 5 minute market is one outcome, however many samples it has, so this needs hundreds of markets.

One finding from the first live recording: the model uses Gemini's own Bitcoin price, but the contracts settle on a separate index. In the first recorded market Gemini's price ran above the index, which pushes the model towards "Up". Correcting for that gap is the next step.

## Known limits

- The model assumes normally distributed returns and no drift.
- The strike and settlement come from an index, not from the price the model watches.
- Paper fills assume the displayed quantity is still there. Real orders would compete for it and arrive later.
- `FlatBook` expects small, dense order ids. An exchange with sparse ids would need a lookup table in front.
