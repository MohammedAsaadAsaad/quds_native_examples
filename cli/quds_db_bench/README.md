# QudsDB Benchmark & Stress Test (`cli/quds_db_bench`)

A standalone benchmark, crash-recovery verifier, and 4-thread concurrency stress test for the pure-Quds [`packages/quds_db`](../../packages/quds_db/README.md) storage engine (**0 lines of C**).

## Build & Run
```bash
quds build --release -o quds_db_bench
./quds_db_bench

# Cross-compile for Windows x86-64 in one command
quds build --release --target windows-x86_64 -o quds_db_bench.exe
```
