#pragma once

#include <linux/types.h>
#include <linux/uaccess.h>

#include <uapi/axivc_region.h>

enum axivc_ring_role {
	AXIVC_RING_ROLE_PUBLISHER = 1,
	AXIVC_RING_ROLE_SUBSCRIBER = 2,
};

void shm_ring_init(
	void *shm_base, size_t shm_region_size, uint64_t channel_key);
ssize_t shm_ring_enqueue(void *base, const char __user *data, size_t len);
int shm_ring_dequeue(
	void *base, char __user *buf, size_t count, size_t *out_len);
ssize_t axivc_region_send(
	void *base, enum axivc_ring_role role, const char __user *data,
	size_t len);
ssize_t axivc_region_recv(
	void *base, enum axivc_ring_role role, char __user *buf, size_t count,
	u64 *sequence, u32 *kind);
bool axivc_region_can_send(void *base, enum axivc_ring_role role);
bool axivc_region_can_recv(void *base, enum axivc_ring_role role);
int axivc_region_validate(
	void *base, size_t shm_region_size, u64 publisher_id, u64 channel_key);
ssize_t axivc_region_recv_request_and_ack(
	void *base, char __user *buf, size_t count, u64 *sequence);
