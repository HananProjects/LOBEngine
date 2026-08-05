# LOBEngine

A C++20 limit order book and matching engine, built to demonstrate low-latency
trading-systems design: cache-friendly data structures, a zero-allocation hot
path, a lock-free SPSC queue verified under ThreadSanitizer, and hand-rolled
binary (ITCH-inspired) and ASCII (FIX-lite) wire protocols connecting a
simulated exchange to a market-making strategy client.

**Status: M3 complete.** The order book and matching engine are implemented and
tested (55 GoogleTest cases total), passing under ASan+UBSan, ThreadSanitizer,
and Release. Order allocation runs through a fixed-capacity
`ObjectPool<Order,Capacity>` — zero malloc/free on the hot path after startup.
`MatchingEngine::submit()` measures p50 ≈ 230-280ns / p99 ≈ 1.2-1.4μs
(single-threaded, in-process; full writeup, including an honest pool-vs-`malloc`
result, in `bench/results/`). M3 added the concurrency and wire-protocol
primitives the full pipeline will run on: a lock-free `SPSCRingBuffer<T>`
proven race-free by a real two-thread stress test under ThreadSanitizer (not
just reviewed), a binary big-endian ITCH-lite market-data codec, an ASCII
SOH-delimited FIX-lite order-entry codec, and a UDP socket primitive proven
over a real loopback send→receive→decode round trip. Wiring these into the
actual multi-threaded gateway/publisher/feed-handler/strategy-client pipeline
against the live matching engine is M4's scope, not repeated in M3. See
`CLAUDE.md` for the full milestone plan, phase status, and machine-specific
gotchas encountered along the way.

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
wire protocol formats) lives in `CLAUDE.md`. Real M2 benchmark numbers (and
the honest pool-vs-malloc methodology writeup) are in `bench/results/`; M4
adds end-to-end wire-to-fill numbers on top.
