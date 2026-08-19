#include <axivc/axivc.h>
#include <axivc/demo_config.h>

#include <stdio.h>
#include <string.h>

static char message[AXIVC_SLOT_PAYLOAD_SIZE + 1];

int main(void)
{
	int ret = 0;
	int received = 0;
	axivc_channel_t *channel = axivc_subscribe(
		AXIVC_DEMO_PUBLISHER_VM_ID, AXIVC_DEMO_CHANNEL_KEY,
		AXIVC_DEMO_TIMEOUT_MS);

	if (!channel) {
		fprintf(stderr, "failed to subscribe AXIVC demo channel\n");
		return 1;
	}

	printf(
		"AXIVC subscriber ready publisher=%llu key=0x%llx\n",
		(unsigned long long)AXIVC_DEMO_PUBLISHER_VM_ID,
		(unsigned long long)AXIVC_DEMO_CHANNEL_KEY);
	while (received < AXIVC_DEMO_MESSAGE_COUNT) {
		size_t len = 0;

		ret = axivc_recv(
			channel, message, AXIVC_SLOT_PAYLOAD_SIZE, &len,
			AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0) {
			fprintf(stderr, "axivc_recv failed: %s\n", axivc_strerror(ret));
			break;
		}
		message[len] = '\0';
		received++;
		printf(
			"AXIVC recv %d/%d: %s\n", received,
			AXIVC_DEMO_MESSAGE_COUNT, message);
		ret = axivc_send(channel, "ack", 3, AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0) {
			fprintf(stderr, "axivc ack failed: %s\n", axivc_strerror(ret));
			break;
		}
	}
	if (ret == 0)
		printf("AXIVC subscriber demo pass\n");

	if (axivc_close(channel) < 0 && ret == 0)
		ret = 1;
	return ret < 0 ? 1 : ret;
}
