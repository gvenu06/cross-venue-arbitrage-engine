# Cross-Venue Arbitrage Engine

A multithreaded C++20 engine that watches the same event on Kalshi and Polymarket and flags (and paper-trades) moments where buying YES on one venue and NO on the other costs less than $1 after fees.

## How it works

1. **Pair validation**: candidate market pairs come from a JSON file. Before a pair is traded, its resolution rules are compared field by field: subject, metric, comparator, threshold, boundary inclusiveness, resolution source and resolution time. Pairs that look alike but settle differently (for example, one settles on CF Benchmarks BRTI and the other on a Binance candle) are rejected with reasons.
2. **Feeds**: one thread per venue holds a TLS WebSocket (OpenSSL, hand-written RFC 6455 framing, ping/pong, reconnect with backoff).
   - Kalshi `orderbook_delta` channel, authenticated with RSA-PSS signed headers. YES ask comes from the best NO bid (`100 - no_bid`). Sequence gaps are counted.
   - Polymarket CLOB `market` channel, handling `book` snapshots and `price_change` updates.
3. **Detection**: feed threads push top-of-book updates onto a shared queue, and a detector thread re-checks every pair touched by an update. It prices both directions (YES on Kalshi + NO on Polymarket, and the reverse), subtracts Kalshi's taker fee (`ceil(0.07 * C * P * (1 - P))`), and sizes to the smaller side.
4. **Execution**: opportunities go to a `Router`. The included `PaperRouter` records fills and P&L. Each quote version is traded at most once.

## Build and run

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/arb_tests
./build/arb_check_pairs config/pairs.example.json
./build/arb_replay 20000 2000

export KALSHI_KEY_ID=...
export KALSHI_KEY_PATH=/path/to/kalshi_private_key.pem
./build/arb_engine config/pairs.json
```

## Replay benchmark

`arb_replay` generates realistic Kalshi and Polymarket JSON messages for 50 pairs and pushes them through the real parsers, queue and detector on separate threads. The message timestamp is taken when parsing starts, so latency covers parse, queue handoff and detection. Measured on a 2-vCPU Xeon @ 2.30GHz:

| Load | Throughput | Parse-to-detect latency |
|---|---|---|
| 2,000 msgs/s per feed (4,000 total) | 4,000 msgs/s | p50 7.6 µs, p99 34 µs |
| Unthrottled | 393K msgs/s | p50 190 µs (queueing under saturation) |

The synthetic books cross often, so the replay's opportunity count and paper P&L say nothing about real markets.
