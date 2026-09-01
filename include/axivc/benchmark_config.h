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

static inline uint64_t axivc_bench_sum_u32_128(const uint32_t *data)
{
#define AXIVC_BENCH_READ_U32(index) ((uint64_t)data[index])
	return 0U + AXIVC_BENCH_READ_U32(0) + AXIVC_BENCH_READ_U32(1) +
	       AXIVC_BENCH_READ_U32(2) + AXIVC_BENCH_READ_U32(3) +
	       AXIVC_BENCH_READ_U32(4) + AXIVC_BENCH_READ_U32(5) +
	       AXIVC_BENCH_READ_U32(6) + AXIVC_BENCH_READ_U32(7) +
	       AXIVC_BENCH_READ_U32(8) + AXIVC_BENCH_READ_U32(9) +
	       AXIVC_BENCH_READ_U32(10) + AXIVC_BENCH_READ_U32(11) +
	       AXIVC_BENCH_READ_U32(12) + AXIVC_BENCH_READ_U32(13) +
	       AXIVC_BENCH_READ_U32(14) + AXIVC_BENCH_READ_U32(15) +
	       AXIVC_BENCH_READ_U32(16) + AXIVC_BENCH_READ_U32(17) +
	       AXIVC_BENCH_READ_U32(18) + AXIVC_BENCH_READ_U32(19) +
	       AXIVC_BENCH_READ_U32(20) + AXIVC_BENCH_READ_U32(21) +
	       AXIVC_BENCH_READ_U32(22) + AXIVC_BENCH_READ_U32(23) +
	       AXIVC_BENCH_READ_U32(24) + AXIVC_BENCH_READ_U32(25) +
	       AXIVC_BENCH_READ_U32(26) + AXIVC_BENCH_READ_U32(27) +
	       AXIVC_BENCH_READ_U32(28) + AXIVC_BENCH_READ_U32(29) +
	       AXIVC_BENCH_READ_U32(30) + AXIVC_BENCH_READ_U32(31) +
	       AXIVC_BENCH_READ_U32(32) + AXIVC_BENCH_READ_U32(33) +
	       AXIVC_BENCH_READ_U32(34) + AXIVC_BENCH_READ_U32(35) +
	       AXIVC_BENCH_READ_U32(36) + AXIVC_BENCH_READ_U32(37) +
	       AXIVC_BENCH_READ_U32(38) + AXIVC_BENCH_READ_U32(39) +
	       AXIVC_BENCH_READ_U32(40) + AXIVC_BENCH_READ_U32(41) +
	       AXIVC_BENCH_READ_U32(42) + AXIVC_BENCH_READ_U32(43) +
	       AXIVC_BENCH_READ_U32(44) + AXIVC_BENCH_READ_U32(45) +
	       AXIVC_BENCH_READ_U32(46) + AXIVC_BENCH_READ_U32(47) +
	       AXIVC_BENCH_READ_U32(48) + AXIVC_BENCH_READ_U32(49) +
	       AXIVC_BENCH_READ_U32(50) + AXIVC_BENCH_READ_U32(51) +
	       AXIVC_BENCH_READ_U32(52) + AXIVC_BENCH_READ_U32(53) +
	       AXIVC_BENCH_READ_U32(54) + AXIVC_BENCH_READ_U32(55) +
	       AXIVC_BENCH_READ_U32(56) + AXIVC_BENCH_READ_U32(57) +
	       AXIVC_BENCH_READ_U32(58) + AXIVC_BENCH_READ_U32(59) +
	       AXIVC_BENCH_READ_U32(60) + AXIVC_BENCH_READ_U32(61) +
	       AXIVC_BENCH_READ_U32(62) + AXIVC_BENCH_READ_U32(63) +
	       AXIVC_BENCH_READ_U32(64) + AXIVC_BENCH_READ_U32(65) +
	       AXIVC_BENCH_READ_U32(66) + AXIVC_BENCH_READ_U32(67) +
	       AXIVC_BENCH_READ_U32(68) + AXIVC_BENCH_READ_U32(69) +
	       AXIVC_BENCH_READ_U32(70) + AXIVC_BENCH_READ_U32(71) +
	       AXIVC_BENCH_READ_U32(72) + AXIVC_BENCH_READ_U32(73) +
	       AXIVC_BENCH_READ_U32(74) + AXIVC_BENCH_READ_U32(75) +
	       AXIVC_BENCH_READ_U32(76) + AXIVC_BENCH_READ_U32(77) +
	       AXIVC_BENCH_READ_U32(78) + AXIVC_BENCH_READ_U32(79) +
	       AXIVC_BENCH_READ_U32(80) + AXIVC_BENCH_READ_U32(81) +
	       AXIVC_BENCH_READ_U32(82) + AXIVC_BENCH_READ_U32(83) +
	       AXIVC_BENCH_READ_U32(84) + AXIVC_BENCH_READ_U32(85) +
	       AXIVC_BENCH_READ_U32(86) + AXIVC_BENCH_READ_U32(87) +
	       AXIVC_BENCH_READ_U32(88) + AXIVC_BENCH_READ_U32(89) +
	       AXIVC_BENCH_READ_U32(90) + AXIVC_BENCH_READ_U32(91) +
	       AXIVC_BENCH_READ_U32(92) + AXIVC_BENCH_READ_U32(93) +
	       AXIVC_BENCH_READ_U32(94) + AXIVC_BENCH_READ_U32(95) +
	       AXIVC_BENCH_READ_U32(96) + AXIVC_BENCH_READ_U32(97) +
	       AXIVC_BENCH_READ_U32(98) + AXIVC_BENCH_READ_U32(99) +
	       AXIVC_BENCH_READ_U32(100) + AXIVC_BENCH_READ_U32(101) +
	       AXIVC_BENCH_READ_U32(102) + AXIVC_BENCH_READ_U32(103) +
	       AXIVC_BENCH_READ_U32(104) + AXIVC_BENCH_READ_U32(105) +
	       AXIVC_BENCH_READ_U32(106) + AXIVC_BENCH_READ_U32(107) +
	       AXIVC_BENCH_READ_U32(108) + AXIVC_BENCH_READ_U32(109) +
	       AXIVC_BENCH_READ_U32(110) + AXIVC_BENCH_READ_U32(111) +
	       AXIVC_BENCH_READ_U32(112) + AXIVC_BENCH_READ_U32(113) +
	       AXIVC_BENCH_READ_U32(114) + AXIVC_BENCH_READ_U32(115) +
	       AXIVC_BENCH_READ_U32(116) + AXIVC_BENCH_READ_U32(117) +
	       AXIVC_BENCH_READ_U32(118) + AXIVC_BENCH_READ_U32(119) +
	       AXIVC_BENCH_READ_U32(120) + AXIVC_BENCH_READ_U32(121) +
	       AXIVC_BENCH_READ_U32(122) + AXIVC_BENCH_READ_U32(123) +
	       AXIVC_BENCH_READ_U32(124) + AXIVC_BENCH_READ_U32(125) +
	       AXIVC_BENCH_READ_U32(126) + AXIVC_BENCH_READ_U32(127);
#undef AXIVC_BENCH_READ_U32
}

static inline uint64_t axivc_bench_checksum(const uint8_t *data, uint32_t len)
{
	uint64_t checksum = 0;
	uint32_t words = len / 4U;
	const uint32_t *word_ptr = (const uint32_t *)data;
	uint32_t consumed = words * 4U;
	uint32_t i = 0;

	for (; i + 128U <= words; i += 128U)
		checksum += axivc_bench_sum_u32_128(word_ptr + i);
	for (; i < words; i++)
		checksum += word_ptr[i];
	for (i = consumed; i < len; i++)
		checksum += data[i];
	return checksum;
}

static inline uint64_t axivc_bench_bandwidth_centi_mib(uint64_t usec, uint64_t bytes)
{
	if (usec == 0)
		return 0;
	return (bytes * 100000000ULL) / (usec * 1024ULL * 1024ULL);
}
