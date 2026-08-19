#include <axivc/axivc.h>
#include <axivc/demo_config.h>

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static char message[AXIVC_SLOT_PAYLOAD_SIZE + 1];

int main(void)
{
	int ret = 0;
	axivc_channel_t *channel =
		axivc_publish(AXIVC_DEMO_CHANNEL_KEY, AXIVC_DEMO_CHANNEL_SIZE);

	if (!channel) {
		fprintf(stderr, "failed to publish AXIVC demo channel\n");
		return 1;
	}

	printf(
		"AXIVC publisher ready key=0x%llx size=%llu\n",
		(unsigned long long)AXIVC_DEMO_CHANNEL_KEY,
		(unsigned long long)AXIVC_DEMO_CHANNEL_SIZE);
	while (scanf("%48s", message) == 1) {
		ret = axivc_send(
			channel, message, strlen(message), AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0) {
			fprintf(stderr, "axivc_send failed: %s\n", axivc_strerror(ret));
			break;
		}
		printf("AXIVC published: %s\n", message);
	}

	if (AXIVC_DEMO_PUBLISHER_LINGER_MS > 0)
		usleep(AXIVC_DEMO_PUBLISHER_LINGER_MS * 1000);

	if (axivc_close(channel) < 0 && ret == 0)
		ret = 1;
	return ret < 0 ? 1 : ret;
}
