# Arsitektur adv-shm-bridge-dotnet-cpp

- **Shared Memory:** POSIX `shm_open` + `mmap` dengan header `ShmRingHeader` dan `SHM_RING_CAPACITY` slot (`ShmSlotHeader` + payload).
- **Concurrency:** Atomic `seq` (`seqlock` gaya ganjil/genap) + `memory_order_release` saat commit dan `memory_order_acquire` saat baca.
- **Integritas:** CRC32 IEEE per payload; reader menolak *torn read* atau *CRC mismatch*.
- **Crash Recovery:** `writer_pid` & `writer_heartbeat_ns` mendeteksi daemon mati (`SIGKILL`) agar C# dapat *reattach* / reset.
