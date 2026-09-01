#include <axivc/axivc.h>
#include <axivc/demo_config.h>

#include <errno.h>
#include <string.h>

#include <zephyr/kernel.h>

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
	for (;;)
	{
		int ret = pop_line(reader, out, cap, out_len);
		if (ret != -EAGAIN)
			return ret;

		char chunk[AXIVC_SLOT_PAYLOAD_SIZE];
		size_t chunk_len = 0;

		ret = axivc_recv(
			channel, chunk, sizeof(chunk), &chunk_len,
			AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0)
			return ret;
		while (chunk_len && chunk[chunk_len - 1] == '\0')
			chunk_len--;
		if (chunk_len > sizeof(reader->pending) - reader->len)
			return -EMSGSIZE;
		memcpy(reader->pending + reader->len, chunk, chunk_len);
		reader->len += chunk_len;
	}
}

int main(void)
{
	int ret = 0;
	axivc_channel_t *channel =
		axivc_publish(AXIVC_DEMO_CHANNEL_KEY, AXIVC_DEMO_CHANNEL_SIZE);
	struct line_reader reader = {};

	if (!channel)
	{
		printk("AXIVC Zephyr-Starry publish failed\n");
		return 1;
	}

	printk(
		"AXIVC Zephyr-Starry ready key=0x%llx count=%d\n",
		(unsigned long long)AXIVC_DEMO_CHANNEL_KEY, AXIVC_DEMO_MESSAGE_COUNT);

	k_sleep(K_MSEC(AXIVC_ZEPHYR_STARRY_START_DELAY_MS));

	for (int seq = 1; seq <= AXIVC_DEMO_MESSAGE_COUNT; seq++)
	{
		char message[AXIVC_SLOT_PAYLOAD_SIZE];

		snprintk(message, sizeof(message), "zephyr-to-starry-%d\n", seq);
		ret = axivc_send(
			channel, message, strlen(message), AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0)
		{
			printk("AXIVC Zephyr send failed: %s\n", axivc_strerror(ret));
			goto out;
		}
		printk(
			"AXIVC Zephyr sent %d/%d: %s\n", seq, AXIVC_DEMO_MESSAGE_COUNT,
			message);
	}

	for (int seq = 1; seq <= AXIVC_DEMO_MESSAGE_COUNT; seq++)
	{
		char reply[AXIVC_SLOT_PAYLOAD_SIZE + 1];
		size_t len = 0;

		ret = recv_line(channel, &reader, reply, AXIVC_SLOT_PAYLOAD_SIZE, &len);
		if (ret < 0)
		{
			printk("AXIVC Zephyr recv failed: %s\n", axivc_strerror(ret));
			goto out;
		}
		reply[len] = '\0';
		printk(
			"AXIVC Zephyr received %d/%d: %s\n", seq, AXIVC_DEMO_MESSAGE_COUNT,
			reply);
	}

	printk("AXIVC Zephyr-Starry pass\n");

out:
	axivc_close(channel);
	return ret < 0 ? 1 : 0;
}
