#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    SHM_BRIDGE_MAGIC = 0x53484D31u,
    SHM_BRIDGE_VERSION = 1u,
    SHM_RING_CAPACITY = 64u,
    SHM_PAYLOAD_MAX_BYTES = 256u
};

#pragma pack(push, 1)
typedef struct ShmSlotHeader {
    uint64_t seq;
    uint64_t timestamp_ns;
    uint32_t payload_len;
    uint32_t crc32;
    uint32_t flags;
    uint32_t reserved;
} ShmSlotHeader;

typedef struct ShmRingHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t capacity;
    uint32_t payload_max_bytes;
    uint64_t write_index;
    uint64_t writer_pid;
    uint64_t writer_heartbeat_ns;
} ShmRingHeader;
#pragma pack(pop)

#ifdef __cplusplus
}
#endif
