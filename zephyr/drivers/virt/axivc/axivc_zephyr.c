#include <axivc/axivc.h>
#include <axivc/zephyr_platform.h>
#include <uapi/axivc_region.h>

#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

struct axivc_channel
{
	bool allocated;
	enum axivc_zephyr_role role;
	struct axivc_zephyr_transport transport;
	uint64_t sequence;
};

static axivc_channel_t channels[CONFIG_AXIVC_MAX_CHANNELS];

static uint32_t load_acquire_u32(const axivc_u32 *value)
{
	return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}

static uint32_t load_relaxed_u32(const axivc_u32 *value)
{
	return __atomic_load_n(value, __ATOMIC_RELAXED);
}

static void store_release_u32(axivc_u32 *value, uint32_t new_value)
{
	__atomic_store_n(value, new_value, __ATOMIC_RELEASE);
}

static int errno_result(int err) { return -err; }

static int timed_out(int64_t start_ms, int timeout_ms)
{
	if (timeout_ms < 0)
		return 0;
	return k_uptime_get() - start_ms >= timeout_ms;
}

static struct axivc_ring *publisher_to_subscriber(struct axivc_region *region)
{
	return &region->publisher_to_subscriber;
}

static struct axivc_ring *subscriber_to_publisher(struct axivc_region *region)
{
	return &region->subscriber_to_publisher;
}

static struct axivc_ring *tx_ring(axivc_channel_t *channel)
{
	struct axivc_region *region = channel->transport.region;

	if (channel->role == AXIVC_ZEPHYR_ROLE_PUBLISHER)
		return publisher_to_subscriber(region);
	return subscriber_to_publisher(region);
}

static struct axivc_ring *rx_ring(axivc_channel_t *channel)
{
	struct axivc_region *region = channel->transport.region;

	if (channel->role == AXIVC_ZEPHYR_ROLE_PUBLISHER)
		return subscriber_to_publisher(region);
	return publisher_to_subscriber(region);
}

static void init_ring(struct axivc_ring *ring, uint32_t direction)
{
	memset(ring, 0, sizeof(*ring));
	ring->direction = direction;
	ring->capacity = AXIVC_RING_CAPACITY;
	ring->slot_payload_size = AXIVC_SLOT_PAYLOAD_SIZE;
}

static void init_region(
	struct axivc_region *region, size_t region_size, uint64_t publisher_id,
	uint64_t key)
{
	uint64_t host_publisher_id;
	uint64_t host_key;

	axivc_zephyr_platform_invalidate(
		region, sizeof(region->publisher_id) + sizeof(region->key));
	host_publisher_id = region->publisher_id;
	host_key = region->key;

	memset(region, 0, sizeof(*region));
	region->publisher_id = publisher_id ? publisher_id : host_publisher_id;
	region->key = host_key ? host_key : key;
	region->header.header_size = AXIVC_REGION_HEADER_SIZE;
	region->header.region_size = MIN(region_size, (size_t)UINT32_MAX);
	region->header.features = AXIVC_REGION_FEATURE_SPSC_FIXED_SLOTS;
	region->header.publisher_to_subscriber_offset =
		AXIVC_REGION_PUBLISHER_TO_SUBSCRIBER_OFFSET;
	region->header.subscriber_to_publisher_offset =
		AXIVC_REGION_SUBSCRIBER_TO_PUBLISHER_OFFSET;
	region->header.ring_size = AXIVC_RING_SIZE;
	init_ring(publisher_to_subscriber(region), AXIVC_ROLE_PUBLISHER);
	init_ring(subscriber_to_publisher(region), AXIVC_ROLE_SUBSCRIBER);
	store_release_u32(&region->header.version, AXIVC_REGION_VERSION);
	store_release_u32(&region->header.magic, AXIVC_REGION_MAGIC);
	axivc_zephyr_platform_flush(region, sizeof(*region));
}

static int validate_region(
	struct axivc_region *region, size_t region_size, uint64_t publisher_id,
	uint64_t key)
{
	axivc_zephyr_platform_invalidate(region, sizeof(*region));
	if (region_size < sizeof(*region))
		return errno_result(EINVAL);
	if ((region->publisher_id != publisher_id && region->publisher_id != 0) ||
		region->key != key)
		return errno_result(EINVAL);
	if (load_acquire_u32(&region->header.magic) != AXIVC_REGION_MAGIC)
		return errno_result(EAGAIN);
	if (load_acquire_u32(&region->header.version) != AXIVC_REGION_VERSION)
		return errno_result(EPROTO);
	if (load_relaxed_u32(&region->header.region_size) < sizeof(*region))
		return errno_result(EPROTO);
	if (!(load_relaxed_u32(&region->header.features) &
		  AXIVC_REGION_FEATURE_SPSC_FIXED_SLOTS))
		return errno_result(EPROTO);
	if (load_relaxed_u32(&region->header.publisher_to_subscriber_offset) !=
		AXIVC_REGION_PUBLISHER_TO_SUBSCRIBER_OFFSET)
		return errno_result(EPROTO);
	if (load_relaxed_u32(&region->header.subscriber_to_publisher_offset) !=
		AXIVC_REGION_SUBSCRIBER_TO_PUBLISHER_OFFSET)
		return errno_result(EPROTO);
	if (load_relaxed_u32(&region->header.ring_size) != AXIVC_RING_SIZE)
		return errno_result(EPROTO);
	return 0;
}

static int ring_can_send(struct axivc_ring *ring)
{
	uint32_t tail;
	uint32_t head;

	axivc_zephyr_platform_invalidate(ring, 64);
	tail = load_relaxed_u32(&ring->tail);
	head = load_acquire_u32(&ring->head);
	return (uint32_t)(tail - head) < AXIVC_RING_CAPACITY;
}

static int ring_can_recv(struct axivc_ring *ring)
{
	uint32_t head;
	uint32_t tail;

	axivc_zephyr_platform_invalidate(ring, 64);
	head = load_relaxed_u32(&ring->head);
	tail = load_acquire_u32(&ring->tail);
	return head != tail;
}

static int ring_send(axivc_channel_t *channel, const void *buf, size_t len)
{
	struct axivc_ring *ring = tx_ring(channel);
	struct axivc_message_slot *slot;
	uint32_t tail;
	size_t payload_len = MIN(len, (size_t)AXIVC_SLOT_PAYLOAD_SIZE);

	if (len > AXIVC_SLOT_PAYLOAD_SIZE)
		return errno_result(EMSGSIZE);
	if (!ring_can_send(ring))
		return errno_result(EAGAIN);

	tail = load_relaxed_u32(&ring->tail);
	slot = &ring->slots[tail % AXIVC_RING_CAPACITY];
	memcpy(slot->payload, buf, payload_len);
	if (payload_len < AXIVC_SLOT_PAYLOAD_SIZE)
	{
		memset(
			slot->payload + payload_len, 0,
			AXIVC_SLOT_PAYLOAD_SIZE - payload_len);
	}
	slot->sequence = channel->sequence++;
	slot->len = payload_len;
	slot->kind = AXIVC_MESSAGE_KIND_REQUEST;
	axivc_zephyr_platform_flush(slot, sizeof(*slot));
	store_release_u32(&ring->tail, tail + 1);
	axivc_zephyr_platform_flush(&ring->tail, sizeof(ring->tail));
	return 0;
}

static int
ring_recv(axivc_channel_t *channel, void *buf, size_t cap, size_t *out_len)
{
	struct axivc_ring *ring = rx_ring(channel);
	struct axivc_message_slot *slot;
	uint32_t head;
	uint32_t kind;
	size_t len;

	if (!ring_can_recv(ring))
		return errno_result(EAGAIN);

	head = load_relaxed_u32(&ring->head);
	slot = &ring->slots[head % AXIVC_RING_CAPACITY];
	axivc_zephyr_platform_invalidate(slot, sizeof(*slot));
	kind = load_relaxed_u32(&slot->kind);
	if (kind != AXIVC_MESSAGE_KIND_REQUEST && kind != AXIVC_MESSAGE_KIND_ACK)
		return errno_result(EPROTO);

	len = MIN(
		(size_t)load_relaxed_u32(&slot->len), (size_t)AXIVC_SLOT_PAYLOAD_SIZE);
	if (cap < len)
		return errno_result(EMSGSIZE);
	memcpy(buf, slot->payload, len);
	*out_len = len;
	store_release_u32(&ring->head, head + 1);
	axivc_zephyr_platform_flush(&ring->head, sizeof(ring->head));
	return 0;
}

static axivc_channel_t *alloc_channel(enum axivc_zephyr_role role)
{
	for (size_t i = 0; i < ARRAY_SIZE(channels); i++)
	{
		axivc_channel_t *channel = &channels[i];

		if (channel->allocated)
			continue;
		memset(channel, 0, sizeof(*channel));
		channel->allocated = true;
		channel->role = role;
		channel->transport.role = role;
		return channel;
	}
	return NULL;
}

static void free_channel(axivc_channel_t *channel)
{
	memset(channel, 0, sizeof(*channel));
}

axivc_channel_t *axivc_publish(uint64_t key, size_t channel_size)
{
	int ret;
	axivc_channel_t *channel = alloc_channel(AXIVC_ZEPHYR_ROLE_PUBLISHER);

	if (!channel)
		return NULL;
	ret = axivc_zephyr_platform_publish(key, channel_size, &channel->transport);
	if (ret < 0)
		goto fail;
	if (!channel->transport.region ||
		channel->transport.region_size < sizeof(struct axivc_region))
	{
		ret = -EINVAL;
		goto fail_close;
	}
	channel->transport.key = key;
	init_region(
		channel->transport.region, channel->transport.region_size,
		channel->transport.publisher_id, key);
	return channel;

fail_close:
	axivc_zephyr_platform_close(&channel->transport);
fail:
	free_channel(channel);
	return NULL;
}

axivc_channel_t *
axivc_subscribe(uint64_t publisher_vm_id, uint64_t key, int timeout_ms)
{
	int ret;
	int64_t start_ms = k_uptime_get();
	axivc_channel_t *channel = alloc_channel(AXIVC_ZEPHYR_ROLE_SUBSCRIBER);

	if (!channel)
		return NULL;
	do
	{
		ret = axivc_zephyr_platform_subscribe(
			publisher_vm_id, key, &channel->transport);
		if (ret == 0)
			break;
		axivc_zephyr_platform_wait(&channel->transport, timeout_ms);
	} while (!timed_out(start_ms, timeout_ms));

	if (ret < 0)
		goto fail;
	do
	{
		ret = validate_region(
			channel->transport.region, channel->transport.region_size,
			publisher_vm_id, key);
		if (ret == 0)
			break;
		if (ret != -EAGAIN)
			goto fail_close;
		axivc_zephyr_platform_wait(&channel->transport, timeout_ms);
	} while (!timed_out(start_ms, timeout_ms));
	if (ret < 0)
		goto fail_close;
	return channel;

fail_close:
	axivc_zephyr_platform_close(&channel->transport);
fail:
	free_channel(channel);
	return NULL;
}

int axivc_send(
	axivc_channel_t *channel, const void *buf, size_t len, int timeout_ms)
{
	int ret;
	int64_t start_ms = k_uptime_get();

	if (!channel || !buf)
		return errno_result(EINVAL);
	do
	{
		ret = ring_send(channel, buf, len);
		if (ret == 0)
		{
			axivc_notify(channel);
			return 0;
		}
		if (ret != -EAGAIN)
			return ret;
		axivc_zephyr_platform_wait(&channel->transport, timeout_ms);
	} while (!timed_out(start_ms, timeout_ms));
	return errno_result(ETIMEDOUT);
}

int axivc_recv(
	axivc_channel_t *channel, void *buf, size_t cap, size_t *out_len,
	int timeout_ms)
{
	int ret;
	int64_t start_ms = k_uptime_get();

	if (!channel || !buf || !out_len)
		return errno_result(EINVAL);
	do
	{
		ret = ring_recv(channel, buf, cap, out_len);
		if (ret == 0)
		{
			axivc_notify(channel);
			return 0;
		}
		if (ret != -EAGAIN)
			return ret;
		axivc_zephyr_platform_wait(&channel->transport, timeout_ms);
	} while (!timed_out(start_ms, timeout_ms));
	return errno_result(ETIMEDOUT);
}

int axivc_notify(axivc_channel_t *channel)
{
	if (!channel)
		return errno_result(EINVAL);
	return axivc_zephyr_platform_notify(&channel->transport);
}

void *axivc_shared_region(axivc_channel_t *channel, size_t *out_size)
{
	if (!channel || !channel->transport.region)
	{
		if (out_size)
			*out_size = 0;
		return NULL;
	}
	if (out_size)
		*out_size = channel->transport.region_size;
	return channel->transport.region;
}

void *axivc_mmap(axivc_channel_t *channel, size_t length)
{
	(void)channel;
	(void)length;
	return NULL;
}

int axivc_cache_flush(axivc_channel_t *channel, const void *addr, size_t len)
{
	(void)channel;
	axivc_zephyr_platform_flush(addr, len);
	return 0;
}

int axivc_cache_invalidate(axivc_channel_t *channel, const void *addr, size_t len)
{
	(void)channel;
	axivc_zephyr_platform_invalidate(addr, len);
	return 0;
}

int axivc_close(axivc_channel_t *channel)
{
	int ret;

	if (!channel)
		return errno_result(EINVAL);
	ret = axivc_zephyr_platform_close(&channel->transport);
	free_channel(channel);
	return ret;
}

const char *axivc_strerror(int err)
{
	int code = err < 0 ? -err : err;

	switch (code)
	{
	case 0:
		return "success";
	case EINVAL:
		return "invalid argument";
	case ETIMEDOUT:
		return "operation timed out";
	case ENOENT:
		return "channel not found";
	case ENOTCONN:
		return "channel is not connected";
	case EAGAIN:
		return "ring is full or no message is available";
	case EMSGSIZE:
		return "message is too large for one AXIVC v2 slot";
	case EPROTO:
		return "AXIVC protocol error";
	case ENOSYS:
		return "AXIVC Zephyr platform hooks are not implemented";
	case EIO:
		return "I/O error";
	default:
		return "unknown AXIVC error";
	}
}
