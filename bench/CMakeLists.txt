# Benchmark binaries. Not GoogleTest-based — plain mains that print a
# latency table to stdout. Real numbers only come from manual `release`
# preset runs (see CLAUDE.md); CI only smoke-runs these at build time.

add_executable(bench_pool_vs_malloc bench_pool_vs_malloc.cpp)
target_link_libraries(bench_pool_vs_malloc PRIVATE lobengine_core)

add_executable(bench_matching_engine bench_matching_engine.cpp)
target_link_libraries(bench_matching_engine PRIVATE lobengine_core)
