// Scores the model against the market, then paper trades the difference.
//
//   backtest markets.csv samples.csv [min_edge]
//
// markets.csv  event,expiry,strike,outcome             (outcome: 1 = Up, 0 = Down)
// samples.csv  event,time,spot,bid,bid_qty,ask,ask_qty (0 quantity = no quote)
#include <cstdio>
#include <fstream>
#include <map>
#include <string>

#include "csv.hpp"
#include "pme/model.hpp"
#include "pme/paper.hpp"

struct Market { double expiry, strike; bool up; };

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s markets.csv samples.csv [min_edge]\n", argv[0]);
        return 2;
    }
    std::ifstream markets_file(argv[1]), samples_file(argv[2]);
    if (!markets_file || !samples_file) {
        std::fprintf(stderr, "could not open the input files\n");
        return 2;
    }
    pme::Limits limits;
    if (argc > 3) limits.min_edge = std::stod(argv[3]);

    std::string line;
    std::map<std::string, Market> markets;
    std::getline(markets_file, line);
    while (std::getline(markets_file, line)) {
        const auto c = split(line);
        if (c.size() == 4) markets[c[0]] = {std::stod(c[1]), std::stod(c[2]), c[3] == "1"};
    }

    struct Score { int n = 0; double model = 0, market = 0; };
    std::map<std::string, Score> scores;
    std::map<std::string, pme::PaperAccount> accounts;
    pme::VolEstimator vol;

    std::getline(samples_file, line);
    while (std::getline(samples_file, line)) {
        const auto c = split(line);
        if (c.size() != 7) continue;
        const double t = std::stod(c[1]), spot = std::stod(c[2]);
        vol.update(t, spot);  // volatility only ever sees past prices
        const auto m = markets.find(c[0]);
        if (m == markets.end() || !vol.ready()) continue;
        const Market& mk = m->second;
        // Trade only inside the 5 minute window, once the strike is known.
        const double left = mk.expiry - t;
        if (left <= 0 || left > 300) continue;

        const double fair = pme::prob_up(spot, mk.strike, vol.per_sqrt_second(), left);
        const double bid = std::stod(c[3]), bid_qty = std::stod(c[4]);
        const double ask = std::stod(c[5]), ask_qty = std::stod(c[6]);
        if (bid_qty > 0 && ask_qty > 0) {
            const double y = mk.up, mid = (bid + ask) / 2;
            Score& s = scores[c[0]];
            ++s.n;
            s.model += (fair - y) * (fair - y);
            s.market += (mid - y) * (mid - y);
        }
        accounts.try_emplace(c[0], limits).first->second.consider(fair, bid, bid_qty, ask, ask_qty);
    }

    // Average inside each market first: samples from one market share a result,
    // so the number that matters is markets, not samples.
    double model = 0, market = 0, pnl = 0, fees = 0;
    int samples = 0, trades = 0, wins = 0;
    std::printf("%-20s %7s %7s %7s %7s %9s\n", "event", "result", "model", "market", "trades", "pnl");
    for (auto& [event, s] : scores) {
        auto& acc = accounts.at(event);
        acc.settle(markets.at(event).up);
        std::printf("%-20s %7s %7.3f %7.3f %7d %+9.2f\n", event.c_str(),
                    markets.at(event).up ? "Up" : "Down", s.model / s.n, s.market / s.n,
                    acc.trades(), acc.cash());
        model += s.model / s.n;
        market += s.market / s.n;
        samples += s.n;
        pnl += acc.cash();
        fees += acc.fees();
        trades += acc.trades();
        wins += acc.cash() > 0;
    }
    const double n = static_cast<double>(scores.size());
    if (n == 0) { std::puts("no settled markets in the data"); return 1; }
    std::printf("\n%d markets, %d samples\n", static_cast<int>(n), samples);
    std::printf("Brier score (lower is better): model %.4f, market %.4f\n", model / n, market / n);
    std::printf("Paper trading: %d trades, %+.2f after %.2f in fees, %d of %d markets profitable\n",
                trades, pnl, fees, wins, static_cast<int>(n));
}
