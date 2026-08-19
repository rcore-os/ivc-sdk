#include <axivc/axivc.h>
#include <axivc/demo_config.h>

#include <stdio.h>
#include <string.h>
#include <time.h>

static long long now_ns(void)
{
	struct timespec ts;

	if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
		return 0;
	return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

int main(void)
{
	char payload[AXIVC_SLOT_PAYLOAD_SIZE + 1];
	long long total_rtt_ns = 0;
	long long max_rtt_ns = 0;
	int ret = 0;
	axivc_channel_t *channel =
		axivc_publish(AXIVC_DEMO_CHANNEL_KEY, AXIVC_DEMO_CHANNEL_SIZE);

	if (!channel) {
		fprintf(stderr, "failed to publish AXIVC pingpong channel\n");
		return 1;
	}

	printf(
		"AXIVC pingpong publisher ready key=0x%llx count=%d\n",
		(unsigned long long)AXIVC_DEMO_CHANNEL_KEY,
		AXIVC_DEMO_MESSAGE_COUNT);
	for (int seq = 1; seq <= AXIVC_DEMO_MESSAGE_COUNT; seq++) {
		char ping[AXIVC_SLOT_PAYLOAD_SIZE + 1];
		size_t len = 0;
		long long start_ns;
		long long rtt_ns;

		snprintf(ping, sizeof(ping), "ping-%d", seq);
		start_ns = now_ns();
		ret = axivc_send(
			channel, ping, strlen(ping), AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0) {
			fprintf(stderr, "send %s failed: %s\n", ping, axivc_strerror(ret));
			break;
		}

		ret = axivc_recv(
			channel, payload, AXIVC_SLOT_PAYLOAD_SIZE, &len,
			AXIVC_DEMO_TIMEOUT_MS);
		if (ret < 0) {
			fprintf(stderr, "recv pong failed: %s\n", axivc_strerror(ret));
			break;
		}
		rtt_ns = now_ns() - start_ns;
		total_rtt_ns += rtt_ns;
		if (rtt_ns > max_rtt_ns)
			max_rtt_ns = rtt_ns;
		payload[len] = '\0';
		printf(
			"AXIVC pingpong seq=%d reply=%s rtt_ns=%lld\n", seq,
			payload, rtt_ns);
	}

	if (ret == 0) {
		printf(
			"AXIVC pingpong pass avg_rtt_ns=%lld max_rtt_ns=%lld\n",
			total_rtt_ns / AXIVC_DEMO_MESSAGE_COUNT, max_rtt_ns);
	}

	if (axivc_close(channel) < 0 && ret == 0)
		ret = 1;
	return ret < 0 ? 1 : ret;
}
