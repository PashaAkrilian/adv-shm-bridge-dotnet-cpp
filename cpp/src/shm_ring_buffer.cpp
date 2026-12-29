#include "shm_ring_buffer.hpp"

#include <atomic>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static_assert(sizeof(ShmSlotHeader) == 32, "ShmSlotHeader must be 32 bytes");
static_assert(sizeof(ShmRingHeader) == 40, "ShmRingHeader must be 40 bytes");

struct ShmBridgeHandle {
    int fd = -1;
    void* mem = nullptr;
    std::size_t total_size = 0;
    uint32_t capacity = 0;
    uint32_t payload_max = 0;
    bool owner = false;
};

namespace {

std::size_t slot_stride(uint32_t payload_max) {
    return sizeof(ShmSlotHeader) + static_cast<std::size_t>(payload_max);
}

uint8_t* slot_ptr(ShmBridgeHandle* h, uint64_t idx) {
    auto* base = static_cast<uint8_t*>(h->mem) + sizeof(ShmRingHeader);
    return base + (idx % h->capacity) * slot_stride(h->payload_max);
}

uint64_t now_ns() {
    struct timespec ts {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000000000ULL + static_cast<uint64_t>(ts.tv_nsec);
}

} // namespace

extern "C" {

uint32_t shm_bridge_crc32(const uint8_t* data, uint32_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            uint32_t mask = (crc & 1u) ? 0xFFFFFFFFu : 0u;
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

ShmBridgeHandle* shm_bridge_create(const char* name, uint32_t capacity, uint32_t payload_max) {
    if (!name || capacity == 0 || payload_max == 0) return nullptr;
    int fd = shm_open(name, O_CREAT | O_RDWR, 0666);
    if (fd < 0) return nullptr;

    std::size_t total = sizeof(ShmRingHeader) + static_cast<std::size_t>(capacity) * slot_stride(payload_max);
    if (ftruncate(fd, static_cast<off_t>(total)) != 0) {
        close(fd);
        return nullptr;
    }

    void* mem = mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mem == MAP_FAILED) {
        close(fd);
        return nullptr;
    }

    std::memset(mem, 0, total);
    auto* hdr = static_cast<ShmRingHeader*>(mem);
    hdr->magic = SHM_BRIDGE_MAGIC;
    hdr->version = SHM_BRIDGE_VERSION;
    hdr->capacity = capacity;
    hdr->payload_max_bytes = payload_max;
    hdr->write_index = 0;
    hdr->writer_pid = static_cast<uint64_t>(getpid());
    hdr->writer_heartbeat_ns = now_ns();

    return new ShmBridgeHandle{fd, mem, total, capacity, payload_max, true};
}

ShmBridgeHandle* shm_bridge_open(const char* name) {
    if (!name) return nullptr;
    int fd = shm_open(name, O_RDWR, 0666);
    if (fd < 0) return nullptr;

    ShmRingHeader tmp{};
    if (pread(fd, &tmp, sizeof(tmp), 0) != static_cast<ssize_t>(sizeof(tmp))) {
        close(fd);
        return nullptr;
    }
    if (tmp.magic != SHM_BRIDGE_MAGIC || tmp.capacity == 0 || tmp.payload_max_bytes == 0) {
        close(fd);
        return nullptr;
    }

    std::size_t total = sizeof(ShmRingHeader) + static_cast<std::size_t>(tmp.capacity) * slot_stride(tmp.payload_max_bytes);
    void* mem = mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mem == MAP_FAILED) {
        close(fd);
        return nullptr;
    }

    return new ShmBridgeHandle{fd, mem, total, tmp.capacity, tmp.payload_max_bytes, false};
}

void shm_bridge_close(ShmBridgeHandle* handle) {
    if (!handle) return;
    if (handle->mem && handle->mem != MAP_FAILED) munmap(handle->mem, handle->total_size);
    if (handle->fd >= 0) close(handle->fd);
    delete handle;
}

void shm_bridge_unlink(const char* name) {
    if (name) shm_unlink(name);
}

int shm_bridge_write(
    ShmBridgeHandle* handle,
    const uint8_t* payload,
    uint32_t payload_len,
    uint64_t timestamp_ns) {
    if (!handle || !payload || payload_len > handle->payload_max) return -1;

    auto* hdr = static_cast<ShmRingHeader*>(handle->mem);
    auto* write_idx_atomic = reinterpret_cast<std::atomic<uint64_t>*>(&hdr->write_index);
    uint64_t slot_idx = write_idx_atomic->load(std::memory_order_relaxed);

    uint8_t* ptr = slot_ptr(handle, slot_idx);
    auto* slot = reinterpret_cast<ShmSlotHeader*>(ptr);
    auto* seq_atomic = reinterpret_cast<std::atomic<uint64_t>*>(&slot->seq);

    uint64_t seq = seq_atomic->load(std::memory_order_relaxed);
    if ((seq & 1u) == 1u) seq += 1u;
    seq_atomic->store(seq + 1u, std::memory_order_release);

    uint8_t* dst = ptr + sizeof(ShmSlotHeader);
    std::memcpy(dst, payload, payload_len);
    slot->timestamp_ns = timestamp_ns;
    slot->payload_len = payload_len;
    slot->crc32 = shm_bridge_crc32(payload, payload_len);
    slot->flags = 1u;

    seq_atomic->store(seq + 2u, std::memory_order_release);
    write_idx_atomic->store(slot_idx + 1u, std::memory_order_release);

    auto* hb = reinterpret_cast<std::atomic<uint64_t>*>(&hdr->writer_heartbeat_ns);
    hb->store(now_ns(), std::memory_order_release);
    return 0;
}

int shm_bridge_read_latest(
    ShmBridgeHandle* handle,
    uint8_t* out_payload,
    uint32_t out_capacity,
    uint32_t* out_len,
    uint64_t* out_seq,
    uint64_t* out_timestamp_ns) {
    if (!handle || !out_payload || !out_len) return -1;

    auto* hdr = static_cast<ShmRingHeader*>(handle->mem);
    auto* write_idx_atomic = reinterpret_cast<std::atomic<uint64_t>*>(&hdr->write_index);
    uint64_t w = write_idx_atomic->load(std::memory_order_acquire);
    if (w == 0) return 0;

    for (int retry = 0; retry < 8; ++retry) {
        uint8_t* ptr = slot_ptr(handle, w - 1u);
        auto* slot = reinterpret_cast<ShmSlotHeader*>(ptr);
        auto* seq_atomic = reinterpret_cast<std::atomic<uint64_t>*>(&slot->seq);

        uint64_t s1 = seq_atomic->load(std::memory_order_acquire);
        if ((s1 & 1u) != 0u || s1 == 0u) continue;

        uint32_t len = slot->payload_len;
        uint32_t crc = slot->crc32;
        uint64_t ts = slot->timestamp_ns;
        if (len > handle->payload_max || len > out_capacity) return -1;

        std::memcpy(out_payload, ptr + sizeof(ShmSlotHeader), len);

        std::atomic_thread_fence(std::memory_order_acquire);
        uint64_t s2 = seq_atomic->load(std::memory_order_acquire);
        if (s1 != s2) continue;

        if (shm_bridge_crc32(out_payload, len) != crc) return -1;

        *out_len = len;
        if (out_seq) *out_seq = s2;
        if (out_timestamp_ns) *out_timestamp_ns = ts;
        return 1;
    }
    return -1;
}

uint64_t shm_bridge_writer_pid(ShmBridgeHandle* handle) {
    if (!handle) return 0;
    return static_cast<ShmRingHeader*>(handle->mem)->writer_pid;
}

}
