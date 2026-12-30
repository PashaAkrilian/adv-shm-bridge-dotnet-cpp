# POSIX Seqlock Ring-Buffer Bridge for Native C++17 and Managed .NET 10

![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white)
![.NET 10](https://img.shields.io/badge/.NET-10.0-512BD4?logo=dotnet&logoColor=white)
![POSIX SHM](https://img.shields.io/badge/IPC-POSIX%20Shared%20Memory-2E7D32)
![ARM64 HTIL](https://img.shields.io/badge/HTIL-Jetson%20Nano%20B01%20ARM64-76B900?logo=nvidia&logoColor=white)
![Release](https://img.shields.io/badge/tag-v0.1.0--htil-blue)

A **lock-free, sub-8 µs POSIX Shared Memory IPC bridge** connecting a native **C++17** real-time producer to a zero-allocation **.NET 10 (C#)** managed consumer — engineered for weak-memory **ARM64** edge systems and validated Hardware-in-the-Loop (HTIL) on an **NVIDIA Jetson Nano 4GB B01**.

---

## Verified HTIL Benchmark & Reliability (NVIDIA Jetson Nano 4GB B01)

Measured directly on target hardware (Quad-core ARM Cortex-A57, ARM64 Linux, GCC 9.4.0, linked against `librt` and `libpthread`; $N = 2{,}000$ samples):

| Metric | Measured Result | Engineering Significance |
| :--- | :--- | :--- |
| **Median Latency (`p50`)** | **6.62 µs** | Consistent single-digit microsecond cross-process read path |
| **95th Percentile (`p95`)** | **6.88 µs** | Only **+0.26 µs** above median |
| **99th Percentile (`p99`)** | **7.71 µs** | **1.09 µs** tail jitter (< 0.025% of a 30 FPS / 33.3 ms frame budget) |
| **Abrupt Producer Crash (`SIGKILL`)** | **`SIGKILL_RECOVERY_OK`** | Zero kernel-mutex deadlock; reader detects stale heartbeat/PID and recovers safely |

Recorded in [`CHANGELOG.md`](CHANGELOG.md) (generated from local HTIL logs `artifacts/bench_summary.txt` and `artifacts/sigkill_summary.txt`).

---

## Why This Project Exists

Edge AI, robotics, and industrial telemetry pipelines frequently split workloads across two runtimes:
- **Native C++17** for camera capture, sensor fusion, or TensorRT inference.
- **Managed .NET / C#** for orchestration, control logic, or telemetry services.

Conventional IPC mechanisms create avoidable bottlenecks on constrained edge SoCs:
- **Loopback TCP / Unix domain sockets** incur double kernel copies, syscall overhead, and unpredictable tail latency.
- **Shared-memory `pthread_mutex`** risks **permanent reader deadlock** if the native producer terminates abruptly (`SIGKILL`) while holding the lock.
- **Naive P/Invoke wrappers** allocate byte arrays on every frame, triggering .NET Garbage Collector (GC) pauses.

`adv-shm-bridge-dotnet-cpp` eliminates these failure modes with a compact **18,472-byte** memory-mapped ring buffer, **odd/even seqlock** synchronization tailored for ARMv8 weak memory ordering, per-payload **IEEE CRC-32** integrity checking, and a **zero-GC-allocation** .NET 10 reader.

---

## Architecture & Data Flow

```mermaid
flowchart LR
    subgraph Native["Native Producer (C++17)"]
        D["shm_daemon / libshm_bridge.so\nshm_bridge_write()"]
    end

    subgraph SHM["POSIX Shared Memory (/dev/shm/adv_shm_bridge — 18,472 B)"]
        H["ShmRingHeader (40 B)\nmagic | version | capacity | write_index | writer_pid | heartbeat_ns"]
        S["64 × Ring Slots (288 B each)\nShmSlotHeader (32 B: seq, ts, len, crc32, flags) + Payload (≤ 256 B)"]
    end

    subgraph Managed["Managed Consumer (.NET 10)"]
        R["ShmRingReader (IDisposable)\nP/Invoke + ShmSafeHandle + ReadOnlySpan<byte>"]
    end

    D -- "odd seq → memcpy + CRC-32 → even seq\n(memory_order_release)" --> SHM
    SHM -- "acquire fence + s1 == s2 + CRC-32 verify\n(bounded 8-retry lock-free read)" --> R
```

### Key Systems Engineering Highlights

1. **ARMv8 Weak-Memory Safety (`release`/`acquire`):**
   Unlike x86-64 (TSO), ARM Cortex-A57 allows aggressive load/store reordering across cores. The writer publishes sequence transitions (`seq` odd while writing, even on commit), `write_index`, and `writer_heartbeat_ns` with `std::memory_order_release`, paired with `std::memory_order_acquire` and `std::atomic_thread_fence` on the reader so partial payloads are never observed as valid.
2. **Torn-Read & Corruption Rejection:**
   `shm_bridge_read_latest` reads the latest slot (`write_index - 1`) in a bounded 8-retry loop, verifying `s1 == s2` (even and non-zero) and recomputing **IEEE 802.3 CRC-32** (`0xEDB88320`). Any exhausted retry or CRC mismatch returns `-1`.
3. **Deadlock-Free `SIGKILL` Crash Recovery:**
   Because synchronization is lock-free, killing the C++ producer never stalls the consumer. `ShmRingHeader` exposes `writer_pid` and a monotonic `CLOCK_MONOTONIC` heartbeat (`writer_heartbeat_ns`) for deterministic liveness detection and clean reattachment.
4. **Zero-Allocation .NET 10 Interop & Safe Resource Management:**
   - `ShmSafeHandle` (subclassing `SafeHandleZeroOrMinusOneIsInvalid`) guarantees `shm_bridge_close` (`munmap` + `close`) runs deterministically on disposal or finalization.
   - `ShmRingReader` pre-allocates a reusable 256-byte buffer, pins it via `fixed (byte* p = _buffer)` across `CallingConvention.Cdecl` P/Invoke, and returns a `ReadOnlySpan<byte>` with zero per-read heap allocations.

---

## Binary ABI Contract

Shared structs are strictly 1-byte packed (`#pragma pack(push, 1)` in C++ and `[StructLayout(LayoutKind.Sequential, Pack = 1)]` in C#), enforced at compile time (`static_assert`) and unit-test time (`Marshal.SizeOf<T>()`):

| Struct | Exact Size | Key Fields |
| :--- | :---: | :--- |
| **`ShmRingHeader`** | **40 bytes** | `magic` (`0x53484D31` / `"SHM1"`), `version` (`1`), `capacity` (`64`), `payload_max_bytes` (`256`), `write_index`, `writer_pid`, `writer_heartbeat_ns` |
| **`ShmSlotHeader`** | **32 bytes** | `seq` (odd/even seqlock), `timestamp_ns`, `payload_len`, `crc32` (IEEE 802.3), `flags`, `reserved` |

Default segment footprint: $40 + 64 \times (32 + 256) = \mathbf{18{,}472\text{ bytes}}$ (~18.04 KiB).

---

## Repository Structure

```text
adv-shm-bridge-dotnet-cpp/
├── contracts/                   # Canonical C ABI header (shm_protocol.h)
├── cpp/                         # C++17 shared library (libshm_bridge.so) & producer daemon (shm_daemon)
│   ├── include/shm_ring_buffer.hpp
│   └── src/{shm_ring_buffer.cpp, daemon_main.cpp}
├── dotnet/
│   ├── ShmBridge.slnx
│   ├── src/ShmBridge.Interop/   # .NET 10 P/Invoke bindings, ShmSafeHandle, ShmRingReader
│   └── tests/ShmBridge.Tests/   # xUnit ABI size & end-to-end round-trip verification
├── stil/                        # Python ctypes + mmap bit-flip / torn-read fault-injection script
└── docs/
    ├── architecture.md          # Concise architecture notes
    ├── latex/                   # LaTeX source for the technical report
    └── 2404220026_Dimas Pasha Akrilian_Laporan Proyek.pdf  # Full 10-page technical report (ID)
```

---

## Quick Start

### Prerequisites
- Linux with POSIX shared memory (`/dev/shm`), CMake $\ge$ 3.16, GCC/Clang with C++17 support
- [.NET 10 SDK](https://dotnet.microsoft.com/) (for building and running the managed interop library and xUnit suite)

### 1. Build the C++17 Library & Producer Daemon
```bash
cmake -S cpp -B cpp/build -DCMAKE_BUILD_TYPE=Release
cmake --build cpp/build -j
```

### 2. Run the .NET 10 Interop & ABI Unit Tests
```bash
LD_LIBRARY_PATH="$PWD/cpp/build" dotnet test dotnet/ShmBridge.slnx
```

### 3. Run the C++ Producer Daemon (Optional)
```bash
./cpp/build/shm_daemon --name /adv_shm_bridge --interval-us 1000
```

---

## Documentation

- **Architecture Summary:** [`docs/architecture.md`](docs/architecture.md)
- **Full Technical Report (10 pages, PDF):** [`docs/2404220026_Dimas Pasha Akrilian_Laporan Proyek.pdf`](docs/2404220026_Dimas%20Pasha%20Akrilian_Laporan%20Proyek.pdf)
- **Changelog:** [`CHANGELOG.md`](CHANGELOG.md)
