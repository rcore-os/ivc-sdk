#include <axivc/axivc.h>
#include <axivc/benchmark_config.h>

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#ifndef EBADMSG
#define EBADMSG EPROTO
#endif

static_assert(
	sizeof(struct axivc_bench_message) == AXIVC_SLOT_PAYLOAD_SIZE,
	"AXIVC benchmark message must fit in one slot");

static size_t cstr_len(const char *str)
{
	size_t len = 0;

	while (str[len])
		len++;
	return len;
}

static int write_all(int fd, const char *buf, size_t len)
{
	while (len)
	{
		ssize_t ret = write(fd, buf, len);

		if (ret < 0)
		{
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (ret == 0)
			return -1;
		buf += ret;
		len -= (size_t)ret;
	}
	return 0;
}

static void append_char(char *buf, size_t cap, size_t *len, char ch)
{
	if (*len < cap)
		buf[(*len)++] = ch;
}

static void append_str(char *buf, size_t cap, size_t *len, const char *str)
{
	while (*str)
		append_char(buf, cap, len, *str++);
}

static void append_u64_dec(char *buf, size_t cap, size_t *len, uint64_t value)
{
	char digits[20];
	size_t count = 0;

	do
	{
		digits[count++] = (char)('0' + value % 10);
		value /= 10;
	} while (value);

	while (count)
		append_char(buf, cap, len, digits[--count]);
}

static void append_fixed_2(char *buf, size_t cap, size_t *len, uint64_t centi)
{
	append_u64_dec(buf, cap, len, centi / 100U);
	append_char(buf, cap, len, '.');
	if ((centi % 100U) < 10U)
		append_char(buf, cap, len, '0');
	append_u64_dec(buf, cap, len, centi % 100U);
}

static void log_line(const char *str)
{
	(void)write_all(STDOUT_FILENO, str, cstr_len(str));
}

static void log_error_ret(const char *prefix, int ret)
{
	char line[128];
	size_t len = 0;

	append_str(line, sizeof(line), &len, prefix);
	append_str(line, sizeof(line), &len, " ret=");
	if (ret < 0)
	{
		append_char(line, sizeof(line), &len, '-');
		ret = -ret;
	}
	append_u64_dec(line, sizeof(line), &len, (uint64_t)ret);
	append_char(line, sizeof(line), &len, '\n');
	(void)write_all(STDERR_FILENO, line, len);
}

static uint64_t now_us(void)
{
	struct timespec ts;
	struct timeval tv;

	if (syscall(SYS_clock_gettime, CLOCK_MONOTONIC, &ts) == 0)
		return (uint64_t)ts.tv_sec * 1000000ULL +
		       (uint64_t)ts.tv_nsec / 1000ULL;
	if (syscall(SYS_gettimeofday, &tv, NULL) == 0)
		return (uint64_t)tv.tv_sec * 1000000ULL + (uint64_t)tv.tv_usec;
	return 0;
}

static uint32_t load_u32(volatile uint8_t *base, uint32_t offset)
{
	return __atomic_load_n(
		(volatile uint32_t *)(base + offset), __ATOMIC_ACQUIRE);
}

static void store_u32(volatile uint8_t *base, uint32_t offset, uint32_t value)
{
	__atomic_store_n((volatile uint32_t *)(base + offset), value, __ATOMIC_RELEASE);
}

static axivc_channel_t *wait_for_zephyr_channel(void)
{
	axivc_channel_t *channel;
	uint32_t attempt = 1;

	for (;;)
	{
		channel = axivc_subscribe(
			AXIVC_BENCH_PUBLISHER_VM_ID, AXIVC_BENCH_CHANNEL_KEY, 0);
		if (channel)
			return channel;
		if (attempt == 1 || attempt % 10 == 0)
			log_line("AXIVC Starry benchmark waiting for Zephyr channel\n");
		attempt++;
		usleep(AXIVC_STARRY_SUBSCRIBE_RETRY_MS * 1000);
	}
}

static int recv_message(
	axivc_channel_t *channel, struct axivc_bench_message *msg)
{
	size_t len = 0;
	int ret = axivc_recv(
		channel, msg, sizeof(*msg), &len, AXIVC_BENCH_TIMEOUT_MS);

	if (ret < 0)
		return ret;
	if (len != sizeof(*msg) || msg->magic != AXIVC_BENCH_MAGIC)
		return -EPROTO;
	return 0;
}

static int send_ack(
	axivc_channel_t *channel, const struct axivc_bench_message *data)
{
	struct axivc_bench_message ack = *data;

	ack.type = AXIVC_BENCH_TYPE_ACK;
	return axivc_send(channel, &ack, sizeof(ack), AXIVC_BENCH_TIMEOUT_MS);
}

static int receive_payload(
	axivc_channel_t *channel, volatile uint8_t *window,
	const struct axivc_bench_message *msg,
	uint64_t *bandwidth_x100_sum)
{
	uint64_t start;
	uint64_t elapsed_us;
	uint64_t checksum;
	uint32_t len;
	const uint8_t *payload;
	int ret;

	ret = axivc_cache_invalidate(
		channel, (const void *)window,
		AXIVC_BENCH_SHMEM_PAYLOAD_OFFSET + msg->len);
	if (ret < 0)
		return ret;
	while (load_u32(window, AXIVC_BENCH_SHMEM_FLAG_OFFSET) !=
	       AXIVC_BENCH_SHMEM_VALID)
	{
		usleep(100);
		ret = axivc_cache_invalidate(
			channel, (const void *)window, AXIVC_BENCH_SHMEM_PAYLOAD_OFFSET);
		if (ret < 0)
			return ret;
	}

	len = load_u32(window, AXIVC_BENCH_SHMEM_LEN_OFFSET);
	if (len != msg->len)
		return -EPROTO;
	payload = (const uint8_t *)window + AXIVC_BENCH_SHMEM_PAYLOAD_OFFSET;
	start = now_us();
	checksum = axivc_bench_checksum(payload, len);
	elapsed_us = now_us() - start;
	*bandwidth_x100_sum += axivc_bench_bandwidth_centi_mib(elapsed_us, len);
	if (checksum != msg->value)
		return -EBADMSG;
	store_u32(window, AXIVC_BENCH_SHMEM_FLAG_OFFSET, AXIVC_BENCH_SHMEM_INVALID);
	ret = axivc_cache_flush(
		channel, (const void *)window, AXIVC_BENCH_SHMEM_PAYLOAD_OFFSET);
	if (ret < 0)
		return ret;
	return 0;
}

static void log_u64_hex(char *buf, size_t cap, size_t *len, uint64_t value)
{
	static const char digits[] = "0123456789abcdef";
	bool started = false;

	append_str(buf, cap, len, "0x");
	for (int shift = 60; shift >= 0; shift -= 4)
	{
		uint8_t nibble = (uint8_t)((value >> shift) & 0xfU);

		if (nibble || started || shift == 0)
		{
			append_char(buf, cap, len, digits[nibble]);
			started = true;
		}
	}
}

static void log_subscribe_ok(uint8_t *region)
{
	char line[128];
	size_t len = 0;

	append_str(line, sizeof(line), &len, "ivc bench subscribe ok base=");
	log_u64_hex(line, sizeof(line), &len, (uintptr_t)region);
	append_str(line, sizeof(line), &len, " size=");
	append_u64_dec(line, sizeof(line), &len, AXIVC_BENCH_CHANNEL_SIZE);
	append_char(line, sizeof(line), &len, '\n');
	(void)write_all(STDOUT_FILENO, line, len);
}

static void log_result(
	const struct axivc_bench_message *stats, uint64_t recv_bandwidth_x100_sum)
{
	char line[256];
	size_t len = 0;
	uint64_t send_bw = stats->value;
	uint64_t copy_bw = stats->offset;
	uint64_t flush_bw = stats->reserved;
	uint64_t recv_bw = recv_bandwidth_x100_sum / AXIVC_BENCH_ITERATIONS;

	append_str(line, sizeof(line), &len, "[test_output] average sendBandwidth = ");
	append_fixed_2(line, sizeof(line), &len, send_bw);
	append_str(line, sizeof(line), &len, " MB/s, average copyBandwidth = ");
	append_fixed_2(line, sizeof(line), &len, copy_bw);
	append_str(line, sizeof(line), &len, " MB/s, average flushBandwidth = ");
	append_fixed_2(line, sizeof(line), &len, flush_bw);
	append_str(line, sizeof(line), &len, " MB/s, average receiveBandwidth = ");
	append_fixed_2(line, sizeof(line), &len, recv_bw);
	append_str(line, sizeof(line), &len, " MB/s, testTime = ");
	append_u64_dec(line, sizeof(line), &len, AXIVC_BENCH_ITERATIONS);
	append_str(line, sizeof(line), &len, ", datasize = ");
	append_u64_dec(line, sizeof(line), &len, stats->total_size);
	append_char(line, sizeof(line), &len, '\n');
	(void)write_all(STDOUT_FILENO, line, len);
	log_line("[test_output] ========================================\n");
}

int main(void)
{
	axivc_channel_t *channel = wait_for_zephyr_channel();
	uint8_t *region = (uint8_t *)axivc_mmap(channel, AXIVC_BENCH_CHANNEL_SIZE);
	volatile uint8_t *window;
	uint32_t completed_cases = 0;
	uint64_t recv_bandwidth_x100_sum = 0;
	uint64_t total_bytes = 0;
	int ret = 0;

	if (region == MAP_FAILED)
	{
		log_error_ret("AXIVC Starry benchmark mmap failed", errno);
		axivc_close(channel);
		return 1;
	}
	window = region + sizeof(struct axivc_region);
	log_subscribe_ok(region);
	log_line("[test_output] ========================================\n");

	for (;;)
	{
		struct axivc_bench_message msg = {};

		ret = recv_message(channel, &msg);
		if (ret < 0)
			break;
		if (msg.type == AXIVC_BENCH_TYPE_DATA)
		{
			ret = receive_payload(
				channel, window, &msg, &recv_bandwidth_x100_sum);
			if (ret < 0)
				break;
			total_bytes += msg.len;
			ret = send_ack(channel, &msg);
			if (ret < 0)
				break;
			continue;
		}
		if (msg.type == AXIVC_BENCH_TYPE_STATS)
		{
			log_result(&msg, recv_bandwidth_x100_sum);
			recv_bandwidth_x100_sum = 0;
			completed_cases++;
			continue;
		}
		if (msg.type == AXIVC_BENCH_TYPE_DONE)
		{
			if (completed_cases == AXIVC_BENCH_SIZE_COUNT)
			{
				char line[128];
				size_t len = 0;

				append_str(
					line, sizeof(line), &len,
					"AXVISOR_IVC_BENCH_RESULT=PASS cases=4 testTime=");
				append_u64_dec(
					line, sizeof(line), &len, AXIVC_BENCH_ITERATIONS);
				append_str(line, sizeof(line), &len, " bytes=");
				append_u64_dec(line, sizeof(line), &len, total_bytes);
				append_str(line, sizeof(line), &len, " chunks=");
				append_u64_dec(
					line, sizeof(line), &len,
					AXIVC_BENCH_SIZE_COUNT * AXIVC_BENCH_ITERATIONS);
				append_char(line, sizeof(line), &len, '\n');
				(void)write_all(STDOUT_FILENO, line, len);
				ret = 0;
			}
			else
			{
				ret = -EPROTO;
			}
			break;
		}
		ret = -EPROTO;
		break;
	}

	if (ret < 0)
		log_error_ret("AXIVC Starry benchmark failed", ret);
	munmap(region, AXIVC_BENCH_CHANNEL_SIZE);
	axivc_close(channel);
	return ret < 0 ? 1 : 0;
}
