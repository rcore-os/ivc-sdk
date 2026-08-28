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

		snprintk(message, sizeof(message), "zephyr-to-starry-%d", seq);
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

		ret = axivc_recv(
			channel, reply, AXIVC_SLOT_PAYLOAD_SIZE, &len,
			AXIVC_DEMO_TIMEOUT_MS);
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
