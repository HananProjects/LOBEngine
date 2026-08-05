# LOBEngine

A C++20 limit order book and matching engine, built to demonstrate low-latency
trading-systems design: cache-friendly data structures, a zero-allocation hot
path, a lock-free SPSC queue verified under ThreadSanitizer, and hand-rolled
binary (ITCH-inspired) and ASCII (FIX-lite) wire protocols connecting a
simulated exchange to a market-making strategy client.

**Status: M1 complete.** The order book and matching engine are implemented and
tested (23 GoogleTest cases: price-time priority, partial fills, multi-level
sweeps, cancel isolation, asymmetric modify semantics), passing under ASan+UBSan,
ThreadSanitizer, and Release. Benchmarks and the concurrent pipeline land in the
milestones below — this section will be replaced with real measured numbers once
they exist. See `CLAUDE.md` for the full milestone plan and phase status.

## Build

```sh
brew install cmake ninja   # if not already installed
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Presets: `debug` (ASan+UBSan by default), `debug-tsan` (ThreadSanitizer, for
concurrency tests), `release` (optimized, for real benchmark numbers).

## Design notes

Full rationale (order book data structure, allocator, lock-free queue design,
wire protocol formats) lives in `CLAUDE.md` and will be summarized here with
real benchmark numbers once M2/M4 land.
