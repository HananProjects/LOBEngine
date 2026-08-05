# M2 — `MatchingEngine::submit()` latency

**Machine:** AMD Ryzen 5 4600G (6C/12T), Ubuntu 24.04 under WSL2 on Windows 11
(kernel `5.15.167.4-microsoft-standard-WSL2`), Clang 18.1.3, `release` preset
(`-O3`, no sanitizers). Single-threaded, unpinned. See
`m2-pool-vs-malloc.md` for the note on why this is a different machine from
the Apple Silicon Mac this project started on, and why `max` isn't trustworthy
in a VM.

**Methodology:** book configured `[0, 100000]`, warmed up with 50,000
random limit orders (uniform random side/price/qty, fixed RNG seed 42) to
build realistic resting depth, then 500,000 further `submit()` calls timed
individually via `steady_clock`-based `ScopedTimer` (RNG draws and id/seq
bookkeeping happen *outside* the timed scope — only `submit()` itself is
measured). Order pool capacity (`kOrderPoolCapacity`, 1,048,576) comfortably
covers the ~550K orders this run can produce.

| Run | p50 (ns) | p90 (ns) | p99 (ns) | p99.9 (ns) | max (ns) | mean (ns) |
|---|---|---|---|---|---|---|
| 1 | 230 | 541 | 1,152 | 3,958 | 7,712,607 | 343.0 |
| 2 | 280 | 662 | 1,413 | 14,621 | 6,829,903 | 451.8 |
| 3 | 231 | 562 | 1,212 | 7,846 | 11,538,459 | 381.0 |

## Read

p50 lands around 230-280ns per `submit()` — includes cross-side best-price
lookup, potential multi-level book walk with FIFO unlinking on fills, and
either an in-place quantity reduce or a fresh `ObjectPool::acquire()` +
FIFO `push_back()` for the resting remainder. p99 stays under ~1.5μs; the
p99.9/`max` tail (into the millisecond range on `max`) is WSL2 VM-host
scheduling jitter, not engine behavior — same caveat as the pool
benchmark, and worth re-measuring on bare-metal hardware once available
(the eventual Mac re-run, or a native Linux box) for a trustworthy tail
number.

This isn't wire-to-fill latency (that's M4, once the gateway/feed-handler
threads and SPSC queues exist) — it's in-process matching-engine-only
latency, which is what M2's phase status scoped it as.
