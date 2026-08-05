# M4 — end-to-end wire-to-fill latency

**Machine:** AMD Ryzen 5 4600G (6C/12T), Ubuntu 24.04 under WSL2 on Windows 11
(kernel `5.15.167.4-microsoft-standard-WSL2`), Clang 18.1.3, `release` preset
(`-O3`, no sanitizers). Same machine/session as `m2-*.md`; see that file's
note on why this isn't the Apple Silicon Mac the project started on, and why
`max` isn't trustworthy in a VM.

**Path measured:** `bench_end_to_end` spins up three real threads — the
order-entry gateway, the matching-engine loop, and the MD-publisher — wired
together exactly as `CLAUDE.md`'s architecture diagram describes, connected
by real loopback UDP sockets (not in-process function calls, not a mock).
One large resting Sell order is seeded once; each timed iteration sends a
FIX-lite Buy order over UDP to the gateway and waits (via a second, separate
UDP socket subscribed to the MD feed) for the resulting `TradeMd` to arrive.
The timer starts right before the `sendto()` and stops the moment `decode()`
succeeds on the received `TradeMd` — this is genuinely wire-to-fill-and-back,
not matching-engine-only latency (that's `m2-matching-engine.md`).
`kIterations = 2000`; 3 runs shown.

| Run | p50 (us) | p90 (us) | p99 (us) | p99.9 (us) | max (us) | mean (us) |
|---|---|---|---|---|---|---|
| 1 | 84 | 138 | 376 | 719 | 2,182 | 105.7 |
| 2 | 92 | 149 | 554 | 862 | 2,090 | 116.3 |
| 3 | 90 | 153 | 491 | 848 | 904 | 112.8 |

## Read

p50 lands around 84-92 **microseconds** — roughly **300x** the ~280ns
`MatchingEngine::submit()` takes on its own (`m2-matching-engine.md`). That
gap is real and expected: this path crosses three thread hops and two real
UDP round trips (gateway recvfrom → matching loop → publisher sendto →
this process's monitor recvfrom), each one a kernel syscall plus scheduler
latency, none of which the in-process M2 benchmark touches at all. On a
real NIC instead of loopback, or with kernel-bypass networking (DPDK,
`AF_XDP`), the socket-layer cost would look very different — this number
characterizes *this* pipeline's software wiring, not networking hardware or
a production-grade transport.

**WSL2 adds its own tax on top of that,** and it's compounding rather than
incidental here: three-thread scheduling and loopback socket round trips are
exactly the kind of workload a virtualized kernel handles with more jitter
than bare metal — visible in `max` spiking into the low milliseconds and in
p99/p99.9 being noticeably less stable run-to-run than p50/p90 above. A
bare-metal Linux or the original Apple Silicon Mac would very likely show
tighter, lower numbers; this session had neither available (see `CLAUDE.md`'s
WSL2 toolchain note), so re-measuring there is an honest open item, not a
result claimed here.

**What this number is for:** proving the pipeline is wired correctly and
measuring where time actually goes end-to-end (dominated by the transport,
not the matching logic) — not a claim about production HFT wire-to-fill
latency, which real systems get into the single-digit-microseconds range
only with kernel-bypass NICs and colocation, neither of which this project
has or claims to have.
