# LOBEngine

A C++20 limit order book and matching engine, built to demonstrate low-latency
trading-systems design: cache-friendly data structures, a zero-allocation hot
path, a lock-free SPSC queue verified under ThreadSanitizer, and hand-rolled
binary (ITCH-inspired) and ASCII (FIX-lite) wire protocols connecting a
simulated exchange to a market-making strategy client.

**Status: M2 complete.** The order book and matching engine are implemented and
tested (28 GoogleTest cases: price-time priority, partial fills, multi-level
sweeps, cancel isolation, asymmetric modify semantics, object-pool allocation/
exhaustion/reuse), passing under ASan+UBSan, ThreadSanitizer, and Release. Order
allocation runs through a fixed-capacity `ObjectPool<Order,Capacity>` — zero
malloc/free on the hot path after startup. First measured numbers exist:
`MatchingEngine::submit()` p50 ≈ 230-280ns / p99 ≈ 1.2-1.4μs (single-threaded,
in-process). The pool-vs-`malloc` comparison came back a statistical wash on this
machine (glibc's tcache is itself a free-list allocator for small objects) — full
honest writeup in `bench/results/m2-*.md`. The concurrent pipeline lands in M3.
See `CLAUDE.md` for the full milestone plan, phase status, and machine-specific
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
