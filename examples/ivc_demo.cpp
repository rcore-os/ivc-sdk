#include <axivc/axivc.h>
#include <axivc/demo_config.h>

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

static size_t cstr_len(const char *str)
{
	size_t len = 0;

	while (str[len])
		len++;
	return len;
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

static void append_bytes(char *buf, size_t cap, size_t *len, const char *bytes,
	size_t bytes_len)
{
	for (size_t idx = 0; idx < bytes_len; idx++)
		append_char(buf, cap, len, bytes[idx]);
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

static void append_u64_hex(char *buf, size_t cap, size_t *len, uint64_t value)
{
	static const char hex[] = "0123456789abcdef";
	int started = 0;

	append_str(buf, cap, len, "0x");
	for (int shift = 60; shift >= 0; shift -= 4)
	{
		unsigned int nibble = (unsigned int)((value >> shift) & 0xfU);

		if (nibble || started || shift == 0)
		{
			append_char(buf, cap, len, hex[nibble]);
			started = 1;
		}
	}
}

static int write_all(int fd, const char *buf, size_t len)
{
	while (len)
	{
		ssize_t written = write(fd, buf, len);

		if (written < 0)
		{
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (written == 0)
			return -1;
		buf += written;
		len -= (size_t)written;
	}
	return 0;
}

static void log_line(const char *str)
{
	(void)write_all(STDOUT_FILENO, str, cstr_len(str));
}

static void log_error_ret(const char *prefix, int ret)
{
	char line[96];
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

static void log_ready(void)
{
	char line[128];
	size_t len = 0;

	append_str(line, sizeof(line), &len, "AXIVC Starry peer ready zephyr_vm=");
	append_u64_dec(line, sizeof(line), &len, AXIVC_STARRY_ZEPHYR_VM_ID);
	append_str(line, sizeof(line), &len, " key=");
	append_u64_hex(line, sizeof(line), &len, AXIVC_DEMO_CHANNEL_KEY);
	append_str(line, sizeof(line), &len, " count=");
	append_u64_dec(line, sizeof(line), &len, AXIVC_DEMO_MESSAGE_COUNT);
	append_char(line, sizeof(line), &len, '\n');
	(void)write_all(STDOUT_FILENO, line, len);
}

static void log_message(const char *prefix, int seq, const char *payload,
	size_t payload_len)
{
	char line[160];
	size_t len = 0;

	append_str(line, sizeof(line), &len, prefix);
	append_u64_dec(line, sizeof(line), &len, (uint64_t)seq);
	append_char(line, sizeof(line), &len, '/');
	append_u64_dec(line, sizeof(line), &len, AXIVC_DEMO_MESSAGE_COUNT);
	append_str(line, sizeof(line), &len, ": ");
	append_bytes(line, sizeof(line), &len, payload, payload_len);
	append_char(line, sizeof(line), &len, '\n');
	(void)write_all(STDOUT_FILENO, line, len);
}

static size_t make_reply(char *reply, size_t cap, int seq)
{
	size_t len = 0;

	append_str(reply, cap, &len, "starry-to-zephyr-");
	append_u64_dec(reply, cap, &len, (uint64_t)seq);
	append_char(reply, cap, &len, '\n');
	return len;
}

static size_t trim_trailing_nul(const char *buf, size_t len)
{
	while (len && buf[len - 1] == '\0')
		len--;
	return len;
}

static size_t trim_trailing_line_end(const char *buf, size_t len)
{
	while (len && (buf[len - 1] == '\0' || buf[len - 1] == '\n'))
		len--;
	return len;
}

struct line_reader
{
	char pending[AXIVC_SLOT_PAYLOAD_SIZE * AXIVC_DEMO_MESSAGE_COUNT];
	size_t len;
};

static int pop_line(struct line_reader *reader, char *out, size_t cap,
	size_t *out_len)
{
	for (size_t idx = 0; idx < reader->len; idx++)
	{
		if (reader->pending[idx] != '\n')
			continue;

		if (idx > cap)
			return -EMSGSIZE;
		memcpy(out, reader->pending, idx);
		*out_len = idx;
		memmove(reader->pending, reader->pending + idx + 1,
			reader->len - idx - 1);
		reader->len -= idx + 1;
		return 0;
	}
	return -EAGAIN;
}

static int recv_line(axivc_channel_t *channel, struct line_reader *reader,
	char *out, size_t cap, size_t *out_len)
{
	int ret;

	for (;;)
	{
		ret = pop_line(reader, out, cap, out_len);
		if (ret != -EAGAIN)
			return ret;

		char chunk[AXIVC_SLOT_PAYLOAD_SIZE];
		size_t chunk_len = 0;

		ret = axivc_recv(
			channel, chunk, sizeof(chunk), &chunk_len,
			AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0)
			return ret;
		chunk_len = trim_trailing_nul(chunk, chunk_len);
		if (chunk_len > sizeof(reader->pending) - reader->len)
			return -EMSGSIZE;
		memcpy(reader->pending + reader->len, chunk, chunk_len);
		reader->len += chunk_len;
	}
}

static axivc_channel_t *wait_for_zephyr_channel(void)
{
	axivc_channel_t *channel;
	int attempt = 1;

	for (;;)
	{
		channel = axivc_subscribe(
			AXIVC_STARRY_ZEPHYR_VM_ID, AXIVC_DEMO_CHANNEL_KEY, 0);
		if (channel)
			return channel;
		if (attempt == 1 || attempt % 10 == 0)
			log_line("AXIVC Starry peer waiting for Zephyr channel\n");
		attempt++;
		usleep(AXIVC_STARRY_SUBSCRIBE_RETRY_MS * 1000);
	}
}

int main(void)
{
	int ret = 0;
	axivc_channel_t *channel = wait_for_zephyr_channel();
	struct line_reader reader = {};

	log_ready();

	for (int seq = 1; seq <= AXIVC_DEMO_MESSAGE_COUNT; seq++)
	{
		char message[AXIVC_SLOT_PAYLOAD_SIZE];
		size_t len = 0;

		ret = recv_line(channel, &reader, message, sizeof(message), &len);
		if (ret < 0)
		{
			log_error_ret("AXIVC Starry recv failed", ret);
			goto out;
		}
		len = trim_trailing_nul(message, len);
		log_message("AXIVC Starry recv ", seq, message, len);
	}

	for (int seq = 1; seq <= AXIVC_DEMO_MESSAGE_COUNT; seq++)
	{
		char reply[AXIVC_SLOT_PAYLOAD_SIZE];
		size_t reply_len = make_reply(reply, sizeof(reply), seq);

		ret = axivc_send(channel, reply, reply_len, AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0)
		{
			log_error_ret("AXIVC Starry send failed", ret);
			goto out;
		}
		log_message("AXIVC Starry sent ", seq, reply,
			trim_trailing_line_end(reply, reply_len));
	}

	log_line("AXIVC Starry peer pass\n");

out:
	if (axivc_close(channel) < 0 && ret == 0)
		ret = 1;
	return ret < 0 ? 1 : ret;
}
