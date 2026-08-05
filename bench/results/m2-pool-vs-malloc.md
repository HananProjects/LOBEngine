# M2 — `ObjectPool<Order>` vs `new`/`delete`

**Machine:** AMD Ryzen 5 4600G (6C/12T), Ubuntu 24.04 under WSL2 on Windows 11
(kernel `5.15.167.4-microsoft-standard-WSL2`), Clang 18.1.3, `release` preset
(`-O3`, no sanitizers). Single-threaded, unpinned.

**Note on machine change:** M1's numbers (none published yet) would have come
from the Apple Silicon Mac this project started on; this session ran on a
different Windows machine with no local C++ toolchain, so a WSL2 Ubuntu VM
was set up specifically to get sanitizer-capable clang/cmake/ninja (see
CLAUDE.md's "Known environment gotcha" section). These M2 numbers are **not
apples-to-apples with a future bare-metal run** — WSL2 adds VM-host
scheduling jitter that shows up as occasional multi-hundred-microsecond
`max` spikes below; p50/p90/p99 are the numbers to trust, not `max`.

**Methodology:** `kIterations = 500,000` timed iterations of
acquire+release (pool) / new+delete (malloc), each iteration timed
individually via `steady_clock`-based `ScopedTimer`. Pool capacity is 1024,
cycling a single in-flight object at a time (mirrors one order resting then
cancelling before the next is placed) — a `std::mt19937_64`-free, purely
allocator-bound loop. 3 runs shown; numbers are stable run-to-run.

| Run | Allocator | p50 (ns) | p90 (ns) | p99 (ns) | p99.9 (ns) | max (ns) | mean (ns) |
|---|---|---|---|---|---|---|---|
| 1 | ObjectPool | 19 | 28 | 37 | 46 | 505,090 | 25.8 |
| 1 | new/delete | 19 | 28 | 28 | 28 | 617,994 | 23.1 |
| 2 | ObjectPool | 19 | 28 | 28 | 38 | 68,711 | 22.3 |
| 2 | new/delete | 19 | 28 | 28 | 38 | 35,365 | 21.3 |
| 3 | ObjectPool | 19 | 28 | 37 | 47 | 84,576 | 22.8 |
| 3 | new/delete | 19 | 28 | 28 | 28 | 31,572 | 21.0 |

## Honest read

**The pool does not clearly beat `new`/`delete` here** — p50 is identical
(19ns) across both, and `new`/`delete` is if anything marginally faster on
p99/mean in 2 of 3 runs. This is a real result, not a bug in the benchmark:

- glibc (Ubuntu 24.04 ships glibc 2.39) has had a per-thread **tcache**
  since 2.26 — a lock-free, syscall-free singly-linked free-list for small
  allocations, capped at 7 free chunks per size class by default. A
  single-object acquire/release loop is exactly tcache's best case: it
  *is* a free-list pool, implemented in the allocator itself. Beating it
  in a single-threaded microbenchmark with one object in flight was never
  a realistic bar.
- `ObjectPool::release()` does slightly more work than a tcache pop —
  pointer-arithmetic index recovery (`index_of`) plus a separate
  `free_list_` index array (an extra cache line touched that tcache's
  intrusive free-list, embedded in the freed chunk itself, avoids).
- The `max` column is dominated by WSL2 VM-host scheduling jitter
  (multi-hundred-microsecond stalls), not allocator behavior — visible in
  how unstable it is run-to-run for *both* allocators alike.

**Why the pool is still the right call for M2/M3**, despite not winning
this microbenchmark:

1. **No fallback path.** tcache's per-size-class cap is 7 chunks; past
   that (or on a cross-thread free, which never happens in this
   single-threaded test) glibc falls back to a locked, slower central
   free-list or `mmap`/`sbrk`. `ObjectPool` has no such cliff — it's O(1)
   with a hard, pre-sized ceiling (`kOrderPoolCapacity`), always.
2. **M3 breaks tcache's assumption.** Once SPSC queues feed the matching
   engine from producer threads (M3), orders will routinely be freed on a
   different thread than they were allocated on — exactly the pattern
   that empties tcache and forces glibc onto its slower, lock-protected
   path. The pool's cost model doesn't change under that pattern; malloc's
   does.
3. **Determinism, not just throughput.** A trading system cares about
   worst-case behavior at a given confidence level as much as the median —
   a pool with a fixed capacity and no internal locking removes an entire
   class of allocator-induced tail latency, even where the median doesn't
   move.

A benchmark that stresses cross-thread free patterns (post-M3, once the
SPSC queues exist) would be a fairer test of claim (2); that's a natural
follow-up once M3 lands, not manufactured evidence for M2.
