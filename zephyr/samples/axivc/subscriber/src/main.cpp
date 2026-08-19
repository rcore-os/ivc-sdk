#include <axivc/axivc.h>
#include <axivc/demo_config.h>

#include <string.h>

#include <zephyr/kernel.h>

int main(void)
{
	int ret = 0;
	axivc_channel_t *channel = axivc_subscribe(
		AXIVC_DEMO_PUBLISHER_VM_ID, AXIVC_DEMO_CHANNEL_KEY,
		AXIVC_DEMO_TIMEOUT_MS);

	if (!channel)
	{
		printk("AXIVC Zephyr subscriber open failed\n");
		return 1;
	}

	printk(
		"AXIVC Zephyr subscriber publisher=%llu key=0x%llx\n",
		(unsigned long long)AXIVC_DEMO_PUBLISHER_VM_ID,
		(unsigned long long)AXIVC_DEMO_CHANNEL_KEY);
	for (int seq = 1; seq <= AXIVC_DEMO_MESSAGE_COUNT; seq++)
	{
		char message[AXIVC_SLOT_PAYLOAD_SIZE + 1];
		size_t len = 0;

		ret = axivc_recv(
			channel, message, AXIVC_SLOT_PAYLOAD_SIZE, &len,
			AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0)
		{
			printk("AXIVC recv failed: %s\n", axivc_strerror(ret));
			break;
		}
		message[len] = '\0';
		printk("AXIVC Zephyr subscriber seq=%d msg=%s\n", seq, message);
		ret = axivc_send(channel, "ack", 3, AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0)
		{
			printk("AXIVC ack failed: %s\n", axivc_strerror(ret));
			break;
		}
	}

	axivc_close(channel);
	if (ret == 0)
		printk("AXIVC Zephyr subscriber done\n");
	return ret < 0 ? 1 : 0;
}
