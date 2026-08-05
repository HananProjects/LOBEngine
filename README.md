# LOBEngine

A C++20 limit order book and matching engine, built to demonstrate low-latency
trading-systems engineering for Chicago-area quant/market-making firm
applications (Jump Trading, DRW, Optiver, Akuna Capital, Citadel Securities,
IMC, CME Group). Judged on measured latency numbers with an honest methodology
writeup, not on feature breadth — every number below is real `bench/` output
from this repo, never estimated.

**Status: feature-complete (M0-M4).** The full pipeline below runs as real
threads today: an order-entry gateway decodes FIX-lite orders off a real
loopback UDP socket, a matching-engine thread applies them to the order book
and publishes fills/resting-order events, an MD-publisher thread fans those
out (binary ITCH-lite) to subscribers, and a market-maker strategy client
rebuilds its own view of the book purely from that feed and quotes back
through the gateway. 70 GoogleTest cases — including a real 4-thread
end-to-end integration test with zero mocking anywhere in the path — all
passing under ASan+UBSan, ThreadSanitizer, and Release, on every push (CI runs
the full 3-preset matrix). ~1,600 lines of implementation, ~1,200 of tests.

## Architecture

```
 order-entry gateway ──┐                          ┌── market-data publisher thread
 (FIX-lite parser)     │                          │   (binary ITCH-lite encoder)
                        ▼                          ▲
                 [SPSC ring buffer]         [outbound event queue]
                        │                          │
                        └────► matching engine ◄────┘
                               (single thread:
                                order book +
                                object-pool alloc)
                                       ▲
                                       │  UDP loopback (simulated multicast)
                                       ▼
                              feed handler ──► market-maker strategy client
                              (decodes MD,                (quotes back through
                               rebuilds book view)          the order-entry gateway)
```

- **Order book** — direct-indexed array of price levels + an occupied-level
  bitmap (`std::countr_zero` for O(1) best-bid/ask with bounded rescan on
  empty), intrusive doubly-linked FIFO per level, and an `ObjectPool<T,
  Capacity>` free-list allocator so the order lifecycle does zero malloc/free
  after startup.
- **Matching engine** — single-threaded, add/cancel/modify, limit + market
  orders, strict price-time priority, asymmetric modify semantics
  (quantity-decrease keeps priority; price change or quantity-increase loses
  it, matching real exchange behavior).
- **Concurrency** — a lock-free `SPSCRingBuffer<T>` (cached cursors,
  `alignas(64)` head/tail to avoid false sharing) feeds the matching-engine
  thread. Proven race-free by a real two-`std::thread` producer/consumer
  stress test passing clean under ThreadSanitizer — not just reviewed.
- **Wire protocols** — binary, big-endian, field-by-field ITCH-lite market
  data (dense, fast to encode/decode) and ASCII, SOH-delimited FIX-lite order
  entry reusing real FIX tag numbers (human-debuggable) — the tradeoff split
  is deliberate. Both reject malformed input via an explicit result enum,
  never exceptions or UB.
- **Gateway / publisher / strategy client** — thin wiring layers connected by
  real loopback UDP sockets, not in-process function calls. The market-maker
  strategy client places one static two-sided quote to prove the pipeline
  works end-to-end; it's deliberately not a realistic trading strategy (see
  [Known limitations](#known-limitations)).

Full design rationale (why array+bitmap over `std::map`, why N×SPSC over one
MPSC queue, memory-ordering reasoning, every environment gotcha hit along the
way) is in [`CLAUDE.md`](CLAUDE.md).

## Measured performance

Machine: AMD Ryzen 5 4600G (6C/12T), Ubuntu 24.04 under WSL2 on Windows 11,
Clang 18.1.3, `release` preset (`-O3`, no sanitizers). This is a virtualized
dev environment, not the project's original Apple Silicon Mac or bare-metal
hardware — full caveats, methodology, and multiple runs per number are in
[`bench/results/`](bench/results/); the honest summary:

| Path | p50 | p99 |
|---|---|---|
| `MatchingEngine::submit()`, in-process | ~230-280 ns | ~1.2-1.4 μs |
| `ObjectPool` acquire+release vs `new`/`delete` | statistical wash | — |
| Full wire-to-fill (UDP in → matched → `TradeMd` UDP out) | ~84-92 μs | ~376-554 μs |

Two results here were deliberately **not** massaged to look better than they
are:

- **The pool doesn't beat `malloc` in this benchmark**, and the writeup says
  so: glibc's tcache is itself a lock-free free-list allocator for small,
  single-object-in-flight churn, so a naive microbenchmark was never going to
  show a clean win. The pool's actual value — a hard capacity ceiling and no
  fallback to a locked allocator path under cross-thread frees — is a claim
  the current single-threaded benchmark can't fully exercise; a fairer test
  would stress cross-thread frees the way M3's SPSC queues do in production
  use.
- **Wire-to-fill is ~300x slower than in-process matching**, and that's
  reported as what it is: the cost of three real thread hops and two real
  UDP round trips (kernel syscalls + scheduling), not the matching engine
  being slow. On a real NIC or with kernel-bypass networking the transport
  cost would look completely different — this number characterizes *this*
  pipeline's software wiring on *this* virtualized machine, not a production
  HFT system's wire-to-fill latency.

## Build

```sh
brew install cmake ninja   # macOS, first time only
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

Presets: `debug` (ASan+UBSan by default — not deferred, so correctness and
memory-safety bugs get caught the milestone they're introduced), `debug-tsan`
(ThreadSanitizer, for the concurrency tests), `release` (optimized, for real
benchmark numbers). All three run in CI on every push.

No native Windows toolchain is required or supported — building on Windows
means WSL2 with a real Linux distro (`clang`/`cmake`/`ninja` via `apt`); see
`CLAUDE.md` for the exact setup this project used.

## Project layout

```
include/lobengine/
  core/        order book, matching engine, ObjectPool — dependency-free
  concurrency/ SPSCRingBuffer<T>
  protocol/    fix_lite (ASCII order entry), market_data (binary ITCH-lite)
  net/         UdpSocket (RAII POSIX wrapper)
  exchange/    order_gateway, matching_loop, md_publisher — thin wiring
  strategy/    market_data_book_view, market_maker — thin wiring
  bench/       LatencyHistogram / ScopedTimer
src/           implementations mirroring include/
tests/         mirrors include/, plus tests/integration/ for the real
               4-thread end-to-end test
bench/         bench_matching_engine, bench_pool_vs_malloc, bench_end_to_end
               + bench/results/*.md — committed, diffable snapshots
```

## Known limitations

Written down explicitly rather than left implicit — this is a portfolio
project demonstrating specific systems-engineering skills, not a production
exchange:

- **Single instrument, single process.** No symbol multiplexing, no
  multi-engine sharding.
- **Simulated multicast.** Market data fans out via unicast UDP to a list of
  subscribers, not real IP multicast (`net::UdpSocket` doesn't implement
  IGMP group membership) — explicitly named as a simplification in the
  architecture diagram.
- **FIX-lite, not FIX.** No BeginString/BodyLength/CheckSum envelope, no
  session layer, no `OrigClOrdID`/`ClOrdID` pairing for cancels — a trimmed
  tag=value subset that reuses real FIX tag numbers but isn't wire-compatible
  with a real FIX engine.
- **No dedicated market-data "Update" message.** A modify is represented as
  Delete+Add, the same way real ITCH represents certain order modifications,
  rather than adding a fourth message type this late in the project.
- **The market-maker strategy is intentionally minimal** — one static
  two-sided quote at startup, no continuous re-quoting or inventory
  management. It exists to prove the wiring end-to-end, not to be a
  realistic trading strategy.
- **No kernel-bypass networking, no NIC timestamping, no CPU pinning beyond
  a best-effort hint.** The wire-to-fill number above reflects that; a
  production HFT system's transport layer looks nothing like loopback UDP.
- **Not re-measured on bare metal.** Every number in `bench/results/` comes
  from a WSL2 VM on this session's Windows machine, not the project's
  original Apple Silicon Mac or dedicated hardware — flagged in every
  results file, not hidden.

## Milestones

- [x] **M0** — CMake+Ninja+GoogleTest scaffold, CI skeleton
- [x] **M1** — order book + matching engine, 23 tests
- [x] **M2** — `ObjectPool<T,Capacity>`, latency histogram, benchmarks, 28 tests
- [x] **M3** — `SPSCRingBuffer<T>` (TSan-verified), FIX-lite + ITCH-lite
      codecs, UDP socket primitive, 55 tests
- [x] **M4** — full pipeline wired end-to-end as real threads, real 4-thread
      integration test, wire-to-fill benchmark, 70 tests
- [x] **M5** — this README, full 3-preset CI matrix, TODO sweep (found
      nothing outstanding — the codebase carried no unresolved TODOs by the
      time M5 started)

Full phase-by-phase detail, every environment gotcha, and the two genuine
bugs sanitizers/integration caught along the way (an LSan-only leak Apple's
ASan never surfaced, and a `DecodeResult` namespace collision invisible until
two headers were included together) are in [`CLAUDE.md`](CLAUDE.md).
