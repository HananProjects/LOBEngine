# LOBEngine

A C++20 limit order book and matching engine, built to demonstrate low-latency
trading-systems design: cache-friendly data structures, a zero-allocation hot
path, a lock-free SPSC queue verified under ThreadSanitizer, and hand-rolled
binary (ITCH-inspired) and ASCII (FIX-lite) wire protocols connecting a
simulated exchange to a market-making strategy client.

**Status: M4 complete.** The full pipeline in the architecture diagram below
now runs as real threads: an order-entry gateway decodes FIX-lite orders off
a real loopback UDP socket, a matching-engine thread applies them to the
order book and publishes fills/resting-order events, an MD-publisher thread
fans those out (binary ITCH-lite) to subscribers, and a market-maker
strategy client rebuilds its own view of the book purely from that feed and
quotes back through the gateway. 70 GoogleTest cases total — including a
real 4-thread end-to-end integration test with no mocking anywhere in the
path — all passing under ASan+UBSan, ThreadSanitizer, and Release.

Two honest numbers so far: `MatchingEngine::submit()` in-process is p50 ≈
230-280ns / p99 ≈ 1.2-1.4μs; the *same* order placed over the wire and
observed coming back out as a fill over the MD feed — real UDP sockets,
three thread hops, no shortcuts — is p50 ≈ 84-92μs, about 300x slower.
That gap is the actual cost of the transport layer, not the matching logic,
and the writeup says so plainly (`bench/results/`) rather than only
reporting the flattering number. The `ObjectPool` vs `malloc` comparison
also came back a wash on this machine (glibc's tcache is itself a
free-list allocator) — also written up honestly rather than glossed over.
See `CLAUDE.md` for the full milestone plan, phase status, and
machine-specific gotchas encountered along the way.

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
wire protocol formats, exchange/strategy wiring) lives in `CLAUDE.md`. Every
real benchmark number and its honest methodology writeup — including where
the numbers *didn't* flatter the design — is in `bench/results/`.
