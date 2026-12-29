#pragma once

#include "shm_protocol.h"
#include <cstddef>
#include <cstdint>

extern "C" {

typedef struct ShmBridgeHandle ShmBridgeHandle;

ShmBridgeHandle* shm_bridge_create(const char* name, uint32_t capacity, uint32_t payload_max);
ShmBridgeHandle* shm_bridge_open(const char* name);
void shm_bridge_close(ShmBridgeHandle* handle);
void shm_bridge_unlink(const char* name);

int shm_bridge_write(
	ShmBridgeHandle* handle,
	const uint8_t* payload,
	uint32_t payload_len,
	uint64_t timestamp_ns);

/* Return: 1 = OK, 0 = emty/stale, -1 = CRC mismatch / torn read retry exhausted */
int shm_bridge_read_latest(
	ShmBridgeHandle* handle,
	uint8_t* out_payload,
	uint32_t out_capacity,
	uint32_t* out_len,
	uint64_t* out_seq,
	uint64_t* out_timestamp_ns);

uint64_t shm_bridge_writer_pid(ShmBridgeHandle* handle);
uint32_t shm_bridge_crc32(const uint8_t* data, uint32_t len);

}
