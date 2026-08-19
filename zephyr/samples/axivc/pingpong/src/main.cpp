#include <axivc/axivc.h>
#include <axivc/demo_config.h>

#include <string.h>

#include <zephyr/kernel.h>

int main(void)
{
	int ret = 0;
	axivc_channel_t *channel =
		axivc_publish(AXIVC_DEMO_CHANNEL_KEY, AXIVC_DEMO_CHANNEL_SIZE);

	if (!channel)
	{
		printk("AXIVC Zephyr pingpong publish failed\n");
		return 1;
	}

	for (int seq = 1; seq <= AXIVC_DEMO_MESSAGE_COUNT; seq++)
	{
		char ping[AXIVC_SLOT_PAYLOAD_SIZE];
		char pong[AXIVC_SLOT_PAYLOAD_SIZE + 1];
		size_t len = 0;
		int64_t start = k_uptime_get();

		snprintk(ping, sizeof(ping), "ping-%d", seq);
		ret = axivc_send(channel, ping, strlen(ping), AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0)
			break;
		ret = axivc_recv(
			channel, pong, AXIVC_SLOT_PAYLOAD_SIZE, &len,
			AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0)
			break;
		pong[len] = '\0';
		printk(
			"AXIVC Zephyr pingpong seq=%d pong=%s rtt_ms=%lld\n", seq, pong,
			(long long)(k_uptime_get() - start));
	}

	axivc_close(channel);
	if (ret == 0)
		printk("AXIVC Zephyr pingpong done\n");
	return ret < 0 ? 1 : 0;
}
