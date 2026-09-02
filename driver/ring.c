#include <linux/build_bug.h>
#include <linux/compiler.h>
#include <linux/errno.h>
#include <linux/string.h>

#ifdef CONFIG_ARM64
#include <asm/cacheflush.h>
#endif

#include "includes/ring.h"
#include "includes/utils.h"

static void axivc_cache_flush(const void *addr, size_t len)
{
#ifdef CONFIG_ARM64
	unsigned long start = (unsigned long)addr;

	dcache_clean_poc(start, start + len);
#else
	(void)addr;
	(void)len;
#endif
}

static void axivc_cache_invalidate(const void *addr, size_t len)
{
#ifdef CONFIG_ARM64
	unsigned long start = (unsigned long)addr;

	dcache_inval_poc(start, start + len);
#else
	(void)addr;
	(void)len;
#endif
}

static inline struct axivc_ring *axivc_publisher_to_subscriber_ring(void *base)
{
	return &((struct axivc_region *)base)->publisher_to_subscriber;
}

static inline struct axivc_ring *axivc_subscriber_to_publisher_ring(void *base)
{
	return &((struct axivc_region *)base)->subscriber_to_publisher;
}

static inline struct axivc_ring *
axivc_tx_ring_for_role(void *base, enum axivc_ring_role role)
{
	if (role == AXIVC_RING_ROLE_PUBLISHER)
		return axivc_publisher_to_subscriber_ring(base);
	return axivc_subscriber_to_publisher_ring(base);
}

static inline struct axivc_ring *
axivc_rx_ring_for_role(void *base, enum axivc_ring_role role)
{
	if (role == AXIVC_RING_ROLE_PUBLISHER)
		return axivc_subscriber_to_publisher_ring(base);
	return axivc_publisher_to_subscriber_ring(base);
}

static bool axivc_message_kind_is_known(u32 kind)
{
	return kind == AXIVC_MESSAGE_KIND_REQUEST ||
	       kind == AXIVC_MESSAGE_KIND_ACK;
}

static bool axivc_ring_can_send(struct axivc_ring *ring)
{
	u32 tail = READ_ONCE(ring->tail);
	u32 head;

	axivc_cache_invalidate(&ring->head, sizeof(ring->head));
	head = smp_load_acquire(&ring->head);
	return (u32)(tail - head) < AXIVC_RING_CAPACITY;
}

static bool axivc_ring_can_recv(struct axivc_ring *ring)
{
	u32 head = READ_ONCE(ring->head);
	u32 tail;

	axivc_cache_invalidate(&ring->tail, sizeof(ring->tail));
	tail = smp_load_acquire(&ring->tail);
	return head != tail;
}

static int axivc_ring_send(
	struct axivc_ring *ring, u32 kind, u64 sequence, const u8 *payload,
	size_t payload_len)
{
	struct axivc_message_slot *slot;
	u32 tail;
	u32 slot_index;
	size_t len;

	tail = READ_ONCE(ring->tail);
	if (!axivc_ring_can_send(ring))
		return -EAGAIN;

	slot_index = tail % AXIVC_RING_CAPACITY;
	slot = &ring->slots[slot_index];
	len = min_t(size_t, payload_len, AXIVC_SLOT_PAYLOAD_SIZE);
	memcpy(slot->payload, payload, len);
	if (len < AXIVC_SLOT_PAYLOAD_SIZE)
		memset(slot->payload + len, 0, AXIVC_SLOT_PAYLOAD_SIZE - len);
	WRITE_ONCE(slot->sequence, sequence);
	WRITE_ONCE(slot->len, len);
	WRITE_ONCE(slot->kind, kind);
	axivc_cache_flush(slot, sizeof(*slot));
	smp_store_release(&ring->tail, tail + 1);
	axivc_cache_flush(&ring->tail, sizeof(ring->tail));
	return 0;
}

static int axivc_ring_recv(
	struct axivc_ring *ring, u32 expected_kind, char __user *buf, size_t count,
	u64 *sequence, u32 *kind, size_t *out_len)
{
	struct axivc_message_slot *slot;
	u32 head;
	u32 tail;
	u32 slot_index;
	u32 raw_kind;
	size_t len;

	head = READ_ONCE(ring->head);
	axivc_cache_invalidate(&ring->tail, sizeof(ring->tail));
	tail = smp_load_acquire(&ring->tail);
	if (head == tail)
		return 0;

	slot_index = head % AXIVC_RING_CAPACITY;
	slot = &ring->slots[slot_index];
	axivc_cache_invalidate(slot, sizeof(*slot));
	raw_kind = READ_ONCE(slot->kind);
	if (!axivc_message_kind_is_known(raw_kind))
		return -EPROTO;
	if (expected_kind != 0 && raw_kind != expected_kind)
		return -EPROTO;

	len = min_t(size_t, READ_ONCE(slot->len), AXIVC_SLOT_PAYLOAD_SIZE);
	len = min_t(size_t, len, count);
	if (copy_to_user(buf, slot->payload, len))
		return -EFAULT;

	*sequence = READ_ONCE(slot->sequence);
	if (kind)
		*kind = raw_kind;
	*out_len = len;
	smp_store_release(&ring->head, head + 1);
	axivc_cache_flush(&ring->head, sizeof(ring->head));
	return 1;
}

static int axivc_check_layout(void)
{
	BUILD_BUG_ON(sizeof(struct axivc_region_header) != 32);
	BUILD_BUG_ON(sizeof(struct axivc_message_slot) != 64);
	BUILD_BUG_ON(sizeof(struct axivc_ring) != 1088);
	BUILD_BUG_ON(offsetof(struct axivc_region, publisher_to_subscriber) != 64);
	BUILD_BUG_ON(offsetof(struct axivc_region, subscriber_to_publisher) != 1152);
	BUILD_BUG_ON(sizeof(struct axivc_region) != 2240);
	return 0;
}

static void axivc_ring_init(struct axivc_ring *ring, u32 direction)
{
	memset(ring, 0, sizeof(*ring));
	WRITE_ONCE(ring->direction, direction);
	WRITE_ONCE(ring->capacity, AXIVC_RING_CAPACITY);
	WRITE_ONCE(ring->slot_payload_size, AXIVC_SLOT_PAYLOAD_SIZE);
}

static void axivc_region_init(
	void *base, size_t shm_region_size, u64 publisher_id, u64 channel_key)
{
	struct axivc_region *region = base;
	struct axivc_region_header *header = &region->header;
	u32 region_size = min_t(size_t, shm_region_size, U32_MAX);
	u64 host_publisher_id;
	u64 host_key;

	axivc_cache_invalidate(
		region, sizeof(region->publisher_id) + sizeof(region->key));
	host_publisher_id = READ_ONCE(region->publisher_id);
	host_key = READ_ONCE(region->key);

	memset(region, 0, sizeof(*region));
	WRITE_ONCE(
		region->publisher_id,
		publisher_id != 0 ? publisher_id : host_publisher_id);
	WRITE_ONCE(region->key, host_key != 0 ? host_key : channel_key);
	WRITE_ONCE(header->header_size, sizeof(struct axivc_region_header));
	WRITE_ONCE(header->region_size, region_size);
	WRITE_ONCE(header->features, AXIVC_REGION_FEATURE_SPSC_FIXED_SLOTS);
	WRITE_ONCE(
		header->publisher_to_subscriber_offset,
		offsetof(struct axivc_region, publisher_to_subscriber));
	WRITE_ONCE(
		header->subscriber_to_publisher_offset,
		offsetof(struct axivc_region, subscriber_to_publisher));
	WRITE_ONCE(header->ring_size, sizeof(struct axivc_ring));
	axivc_ring_init(
		axivc_publisher_to_subscriber_ring(base), AXIVC_RING_ROLE_PUBLISHER);
	axivc_ring_init(
		axivc_subscriber_to_publisher_ring(base), AXIVC_RING_ROLE_SUBSCRIBER);
	smp_store_release(&header->version, AXIVC_REGION_VERSION);
	smp_store_release(&header->magic, AXIVC_REGION_MAGIC);
	axivc_cache_flush(region, sizeof(*region));
}

int axivc_region_validate(
	void *base, size_t shm_region_size, u64 publisher_id, u64 channel_key)
{
	struct axivc_region *region = base;
	struct axivc_region_header *header = &region->header;

	axivc_check_layout();
	axivc_cache_invalidate(region, sizeof(*region));
	if (shm_region_size < sizeof(struct axivc_region))
		return -EINVAL;
	if (READ_ONCE(region->publisher_id) != publisher_id ||
		READ_ONCE(region->key) != channel_key)
		return -EINVAL;
	if (smp_load_acquire(&header->magic) != AXIVC_REGION_MAGIC)
		return -EAGAIN;
	if (smp_load_acquire(&header->version) != AXIVC_REGION_VERSION)
		return -EPROTO;
	if (READ_ONCE(header->region_size) < sizeof(struct axivc_region))
		return -EPROTO;
	if (!(READ_ONCE(header->features) & AXIVC_REGION_FEATURE_SPSC_FIXED_SLOTS))
		return -EPROTO;
	if (READ_ONCE(header->publisher_to_subscriber_offset) !=
		offsetof(struct axivc_region, publisher_to_subscriber))
		return -EPROTO;
	if (READ_ONCE(header->subscriber_to_publisher_offset) !=
		offsetof(struct axivc_region, subscriber_to_publisher))
		return -EPROTO;
	if (READ_ONCE(header->ring_size) != sizeof(struct axivc_ring))
		return -EPROTO;
	return 0;
}

ssize_t axivc_region_recv_request_and_ack(
	void *base, char __user *buf, size_t count, u64 *sequence)
{
	static const u8 ack[] = "ack from linux subscriber";
	struct axivc_ring *rx = axivc_publisher_to_subscriber_ring(base);
	struct axivc_ring *tx = axivc_subscriber_to_publisher_ring(base);
	size_t bytes_read = 0;
	int ret;

	ret = axivc_ring_recv(
		rx, AXIVC_MESSAGE_KIND_REQUEST, buf, count, sequence, NULL,
		&bytes_read);
	if (ret <= 0)
		return ret;

	ret = axivc_ring_send(
		tx, AXIVC_MESSAGE_KIND_ACK, *sequence, ack, sizeof(ack) - 1);
	if (ret)
		return ret;

	return bytes_read;
}

ssize_t axivc_region_send(
	void *base, enum axivc_ring_role role, const char __user *data,
	size_t len)
{
	u8 payload[AXIVC_SLOT_PAYLOAD_SIZE];
	size_t payload_len = min_t(size_t, len, AXIVC_SLOT_PAYLOAD_SIZE);
	int ret;

	if (len > AXIVC_SLOT_PAYLOAD_SIZE)
		return -EMSGSIZE;
	if (copy_from_user(payload, data, payload_len))
		return -EFAULT;

	ret = axivc_ring_send(
		axivc_tx_ring_for_role(base, role), AXIVC_MESSAGE_KIND_REQUEST, 0,
		payload, payload_len);
	if (ret)
		return ret;
	return payload_len;
}

ssize_t axivc_region_recv(
	void *base, enum axivc_ring_role role, char __user *buf, size_t count,
	u64 *sequence, u32 *kind)
{
	size_t bytes_read = 0;
	int ret;

	ret = axivc_ring_recv(
		axivc_rx_ring_for_role(base, role), 0, buf, count, sequence, kind,
		&bytes_read);
	if (ret <= 0)
		return ret;
	return bytes_read;
}

bool axivc_region_can_send(void *base, enum axivc_ring_role role)
{
	return axivc_ring_can_send(axivc_tx_ring_for_role(base, role));
}

bool axivc_region_can_recv(void *base, enum axivc_ring_role role)
{
	return axivc_ring_can_recv(axivc_rx_ring_for_role(base, role));
}

void shm_ring_init(void *shm_base, size_t shm_region_size, uint64_t channel_key)
{
	if (shm_region_size < sizeof(struct axivc_region))
	{
		ERROR(
			"%s: Shared memory region size is too small: %zu bytes, "
			"minimum required is %zu bytes\n",
			__func__, shm_region_size, sizeof(struct axivc_region));
		return;
	}

	axivc_check_layout();
	axivc_region_init(shm_base, shm_region_size, 0, channel_key);
}

ssize_t shm_ring_enqueue(void *base, const char __user *data, size_t len)
{
	return axivc_region_send(base, AXIVC_RING_ROLE_PUBLISHER, data, len);
}

/// @brief Dequeue data from the shared memory ring buffer.
/// @param base     Pointer to the base of the shared memory region.
/// @param buf      User-space buffer to store the dequeued data.
/// @param count    Maximum number of bytes to dequeue. If `count` is 0, the
///                 entire slot will be dequeued.
/// @param out_len  Pointer to store the length of the dequeued data.
/// @return `true` if data was dequeued successfully, `false` if the ring is
/// empty.
int shm_ring_dequeue(
	void *base, char __user *buf, size_t count, size_t *out_len)
{
	u64 sequence = 0;
	ssize_t ret;

	ret = axivc_region_recv_request_and_ack(base, buf, count, &sequence);
	if (ret < 0)
		return ret;
	*out_len = ret;
	return 0;
}
