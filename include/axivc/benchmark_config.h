#pragma once

#include <stddef.h>
#include <stdint.h>

#include <uapi/axivc_region.h>

#ifndef AXIVC_BENCH_PUBLISHER_VM_ID
#define AXIVC_BENCH_PUBLISHER_VM_ID 2ULL
#endif

#ifndef AXIVC_BENCH_CHANNEL_KEY
#define AXIVC_BENCH_CHANNEL_KEY 0x49564302ULL
#endif

#ifndef AXIVC_BENCH_CHANNEL_SIZE
#define AXIVC_BENCH_CHANNEL_SIZE (16ULL * 1024ULL * 1024ULL)
#endif

#ifndef AXIVC_BENCH_ITERATIONS
#define AXIVC_BENCH_ITERATIONS 100U
#endif

#ifndef AXIVC_BENCH_TIMEOUT_MS
#define AXIVC_BENCH_TIMEOUT_MS 60000
#endif

#ifndef AXIVC_STARRY_SUBSCRIBE_RETRY_MS
#define AXIVC_STARRY_SUBSCRIBE_RETRY_MS 500
#endif

#define AXIVC_BENCH_MAGIC 0x43564942U
#define AXIVC_BENCH_TYPE_DATA 1U
#define AXIVC_BENCH_TYPE_ACK 2U
#define AXIVC_BENCH_TYPE_STATS 3U
#define AXIVC_BENCH_TYPE_DONE 4U
#define AXIVC_BENCH_TYPE_FAIL 5U
#define AXIVC_BENCH_SIZE_COUNT 4U
#define AXIVC_BENCH_SHMEM_FLAG_OFFSET 0U
#define AXIVC_BENCH_SHMEM_LEN_OFFSET 4U
#define AXIVC_BENCH_SHMEM_PAYLOAD_OFFSET 8U
#define AXIVC_BENCH_SHMEM_INVALID 0U
#define AXIVC_BENCH_SHMEM_VALID 1U
#define AXIVC_BENCH_MAX_DATA_SIZE (10U * 1024U * 1024U)

#if defined(__GNUC__)
#define AXIVC_BENCH_PACKED __attribute__((packed))
#else
#define AXIVC_BENCH_PACKED
#endif

struct AXIVC_BENCH_PACKED axivc_bench_message {
	uint32_t magic;
	uint32_t type;
	uint32_t case_index;
	uint32_t iteration;
	uint64_t offset;
	uint32_t len;
	uint32_t reserved;
	uint64_t total_size;
	uint64_t value;
};

static inline uint32_t axivc_bench_size_at(size_t index)
{
	switch (index)
	{
	case 0:
		return 256U * 1024U;
	case 1:
		return 512U * 1024U;
	case 2:
		return 1024U * 1024U;
	default:
		return 10U * 1024U * 1024U;
	}
}

static inline uint8_t axivc_bench_byte(uint32_t offset)
{
	uint32_t value = offset * 2654435761U;

	value ^= value >> 16;
	value *= 2246822519U;
	value ^= value >> 13;
	return (uint8_t)value;
}

static inline void axivc_bench_fill(uint8_t *buf, uint32_t len)
{
	for (uint32_t i = 0; i < len; i++)
		buf[i] = axivc_bench_byte(i);
}

static inline uint64_t axivc_bench_checksum(const uint8_t *data, uint32_t len)
{
	uint64_t checksum = 0;
	uint32_t words = len / 4U;
	const uint32_t *word_ptr = (const uint32_t *)data;
	uint32_t consumed = words * 4U;

	for (uint32_t i = 0; i < words; i++)
		checksum += word_ptr[i];
	for (uint32_t i = consumed; i < len; i++)
		checksum += data[i];
	return checksum;
}

static inline uint64_t axivc_bench_bandwidth_centi_mib(uint64_t usec, uint64_t bytes)
{
	if (usec == 0)
		return 0;
	return (bytes * 100000000ULL) / (usec * 1024ULL * 1024ULL);
}
