"""Record Gemini's public BTC 5 minute markets. Read only, no account or key.

    pip install websockets
    python tools/record.py --minutes 120 --out data

Writes recording.jsonl (raw messages) and markets.csv (strike and result).
"""
import argparse
import asyncio
import csv
import json
import time
import urllib.request
from datetime import datetime
from pathlib import Path

import websockets

REST = "https://api.gemini.com/v1/prediction-markets/events"
FEED = "wss://ws.gemini.com?snapshot=-1"


def get(url):
    with urllib.request.urlopen(url, timeout=15) as r:
        return json.load(r)


def expiry(event):
    return datetime.fromisoformat(event["expiryDate"].replace("Z", "+00:00")).timestamp()


def current_market():
    events = get(f"{REST}?status=active&category=crypto&limit=50")["data"]
    open_now = [e for e in events if e["ticker"].startswith("BTC05M") and expiry(e) > time.time() + 2]
    return min(open_now, key=expiry)


async def record_market(event, out):
    """Stream one market until it expires, reconnecting if the feed drops."""
    symbol = event["contracts"][0]["instrumentSymbol"]
    end = expiry(event) + 1
    while time.time() < end:
        out.write(json.dumps({"event": event["ticker"]}, separators=(",", ":")) + "\n")
        try:
            async with websockets.connect(FEED) as ws:
                await ws.send(json.dumps({"id": "1", "method": "subscribe",
                                          "params": [f"{symbol}@depth@100ms", "btcusd@bookTicker"]}))
                last = None
                while time.time() < end:
                    raw = await asyncio.wait_for(ws.recv(), timeout=20)
                    out.write(raw + "\n")
                    msg = json.loads(raw)
                    if msg.get("e") == "depthUpdate":
                        if last is not None and msg["U"] > last + 1:
                            break  # missed an update: reconnect for a fresh book
                        last = msg["u"]
        except (OSError, asyncio.TimeoutError, websockets.WebSocketException) as err:
            print("reconnecting:", err)
            await asyncio.sleep(1)


def result(ticker):
    """Strike and outcome, or None while the market has not settled."""
    contract = get(f"{REST}/{ticker}")["contracts"][0]
    strike = (contract.get("strike") or {}).get("value")
    side = contract.get("resolutionSide")
    if not strike or side not in ("yes", "no"):
        return None
    return strike, int(side == "yes")


async def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--minutes", type=float, default=120)
    ap.add_argument("--out", type=Path, default=Path("data"))
    args = ap.parse_args()
    args.out.mkdir(exist_ok=True)

    seen = []
    stop = time.time() + args.minutes * 60
    with open(args.out / "recording.jsonl", "w") as out:
        while time.time() < stop:
            event = current_market()
            seen.append(event)
            print("recording", event["ticker"])
            await record_market(event, out)

    print("waiting for the last market to settle")
    await asyncio.sleep(90)
    with open(args.out / "markets.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["event", "expiry", "strike", "outcome"])
        for event in seen:
            r = result(event["ticker"])
            if r:
                w.writerow([event["ticker"], int(expiry(event)), *r])


if __name__ == "__main__":
    asyncio.run(main())
