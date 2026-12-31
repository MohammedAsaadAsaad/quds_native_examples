# `quds_db` — Pure-Quds Embedded Binary Storage Engine

An external library package written **100% in pure Quds (0 lines of C)** built strictly on top of the general-purpose standard library (`core/mem`, `alloc/buf`, `std/fs`, and `Mutex`).

## Architecture
- **4096-byte Binary Header Page** (`QDB1` magic, version, live stats, and IEEE CRC32 checksum).
- **Write-Ahead Log (WAL)** with per-record CRC32 framing and automatic torn-tail truncation on crash recovery.
- **Lazy Random-Access Disk Reads** via `std/fs.File.read_at(offset, len)` with CRC32 verification on every read.
- **Atomic Compaction (`checkpoint`)** rewriting live records to a compacted file, flushing to disk, and swapping atomically via `fs.rename`.
- **Thread-Safe Concurrency** via `Mutex.lock()` / `Mutex.unlock()` allowing multiple OS threads to share one `Database` instance safely.

## Usage in `quds.toml`
```toml
[dependencies]
quds_db = { path = "../../packages/quds_db" }
```
