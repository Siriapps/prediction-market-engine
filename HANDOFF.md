# Handoff: Prediction Market Engine

For anyone picking this up, person or AI assistant. Last updated Dec 24, 2026.

## The short version

A C++20 order book plus a fake-money trading simulator for Gemini's "Will Bitcoin be up in 5 minutes?" markets. The code works and all tests pass. **We don't yet know whether the model beats the market.** The next job is to collect more data and fix a known bias in the model.

**Owner:** Lakshmi Siri Appalaneni
**Repo:** github.com/Siriapps/prediction-market-engine (private)
**Why it exists:** a C++ and trading project for quant programs. Being correct, measured and explainable matters more than showing a profit.

## Where things stand

| Part | Status |
|---|---|
| Order book, simple version (`map_book.hpp`) | Done, tested |
| Order book, fast version (`flat_book.hpp`) | Done, tested against the simple one |
| Rebuilding Gemini's live book (`feed_book.hpp`, `feed_parser.hpp`) | Done, tested on frames shaped like real ones |
| Fair value, fees, paper trading (`model.hpp`, `paper.hpp`) | Done, tested |
| Recording to backtest, end to end | Works on a small made-up recording |
| `tools/record.py` | Written, **not yet run against the live feed**. The same messages and REST calls were checked from a browser |
| Result on real markets | **Not done** |
| CI | Written, runs on the first push |

## How the data flows

```
Gemini public feed
  -> tools/record.py      saves raw messages (recording.jsonl) and results (markets.csv)
  -> build/sample         rebuilds the order book, writes a row every 5 seconds (samples.csv)
  -> build/backtest       estimates the chance, paper trades, scores against the market
```

The matching engine (`MapBook`, `FlatBook`) is separate from this pipeline. It's what an exchange would run. The backtest uses `FeedBook`, which only mirrors Gemini's book.

## Start here

```
cmake -B build && cmake --build build -j
ctest --test-dir build          # should say 100% passed
build/bench                     # speed numbers for your machine
pip install websockets
python tools/record.py --minutes 15 --out data    # try a short recording first
```

Needs CMake 3.16+, a C++20 compiler (GCC 11 or newer) and Python 3.9+. On Windows, use WSL.

## Next tasks, in order

1. **Rewrite `FlatBook::add` and `cancel` by hand** (Siri). See `STUDY.md`. Done when the tests pass and you can explain each line.
2. **Run the recorder for 15 minutes.** Done when `sample` reports 0 gaps, or recovers from them, and `markets.csv` has a result for each finished market.
3. **Record overnight.** 12 markets an hour, so about 100 in 8 hours. Aim for a few hundred.
4. **Fix the price gap.** The model watches Gemini's Bitcoin price, but contracts settle on a separate index (`LS-LRRR-XBTUSD`). In the first market recorded, Gemini's price sat roughly $15 to $20 higher, which pushes the model towards "Up". Estimate the gap from earlier markets and test the fix only on later ones. Done when the Brier score is reported before and after.
5. **Write up the result in the README,** whatever it is. "It didn't beat the market, and here's why" is a good result.

Later, if useful: delay the paper fills to mimic a slow connection, or replay a day of Nasdaq data through the matching engine.

## Things that will trip you up

- **Update ids overlap.** Gemini starts each depth frame at the id the last one ended on. Only `U > last + 1` is a gap.
- **One side of the book can be empty** near the end of a market. The backtest skips scoring those rows.
- **Units.** Prices are ticks of $0.0001. The live book stores quantities in hundredths of a contract.
- **`FlatBook` ids must be small and dense.** They index straight into an array.
- **A tie counts as "Up".**
- **Samples are not results.** Sixty samples from one market share one outcome. Count markets.
- **Don't tune `min_edge` on the data you report.** That's how a losing strategy looks like a winner.

## Numbers you can quote

| Claim | Evidence |
|---|---|
| 28 to 35 million operations a second | `build/bench`, three runs, one 2.1 GHz Intel Xeon cloud core, generated orders |
| About 5x the first version (4.8x to 6x across runs) | Same benchmark |
| Both versions agree on 2 million random operations | `tests/test_main.cpp`, 10 seeds x 200,000 |

**Don't claim** that it makes money, beats the market, trades live, or reaches these speeds on live data. None of that has been shown.

## Rules for this project

- Public data and fake money only. There's no code for placing orders, and none should be added.
- No API keys in the repo. None are needed.
- Nothing internal from anyone who works at Gemini.
- Any speed or accuracy number in the README must come from a command someone else can run.

## Credit

The first version was written with Claude, and the commit says so. If someone asks, say that plainly, then talk about what you rewrote, measured and found.

## Prompt for a new AI session

> Read HANDOFF.md, README.md and STUDY.md, then run the tests. I'm on task [number]. Explain before you change anything, and don't write `FlatBook::add` or `cancel` for me: review my version instead.
