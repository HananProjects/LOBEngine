# Benchmark binaries. Not GoogleTest-based — plain mains that print a
# latency table to stdout. Real numbers only come from manual `release`
# preset runs (see CLAUDE.md); CI only smoke-runs these at build time.

add_executable(bench_pool_vs_malloc bench_pool_vs_malloc.cpp)
target_link_libraries(bench_pool_vs_malloc PRIVATE lobengine_core)

add_executable(bench_matching_engine bench_matching_engine.cpp)
target_link_libraries(bench_matching_engine PRIVATE lobengine_core)

# M4: real wire-to-fill latency over the full gateway -> matching-engine ->
# MD-publisher pipeline (3 real threads, real loopback UDP), not an
# in-process call.
add_executable(bench_end_to_end bench_end_to_end.cpp)
target_link_libraries(bench_end_to_end PRIVATE lobengine_exchange lobengine_net)
