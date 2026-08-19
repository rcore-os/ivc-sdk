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
		printk("AXIVC Zephyr publisher open failed\n");
		return 1;
	}

	printk(
		"AXIVC Zephyr publisher key=0x%llx\n",
		(unsigned long long)AXIVC_DEMO_CHANNEL_KEY);
	for (int seq = 1; seq <= AXIVC_DEMO_MESSAGE_COUNT; seq++)
	{
		char message[AXIVC_SLOT_PAYLOAD_SIZE];
		char ack[AXIVC_SLOT_PAYLOAD_SIZE + 1];
		size_t ack_len = 0;

		snprintk(message, sizeof(message), "hello-%d", seq);
		ret = axivc_send(
			channel, message, strlen(message), AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0)
		{
			printk("AXIVC send failed: %s\n", axivc_strerror(ret));
			break;
		}
		ret = axivc_recv(
			channel, ack, AXIVC_SLOT_PAYLOAD_SIZE, &ack_len,
			AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0)
		{
			printk("AXIVC recv ack failed: %s\n", axivc_strerror(ret));
			break;
		}
		ack[ack_len] = '\0';
		printk("AXIVC Zephyr publisher seq=%d ack=%s\n", seq, ack);
	}

	axivc_close(channel);
	if (ret == 0)
		printk("AXIVC Zephyr publisher done\n");
	return ret < 0 ? 1 : 0;
}
