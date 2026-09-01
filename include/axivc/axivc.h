#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

typedef struct axivc_channel axivc_channel_t;

typedef enum axivc_role {
	AXIVC_ROLE_PUBLISHER = 1,
	AXIVC_ROLE_SUBSCRIBER = 2,
} axivc_role_t;

typedef struct axivc_options {
	uint64_t key;
	uint64_t publisher_vm_id;
	size_t channel_size;
	int timeout_ms;
} axivc_options_t;

axivc_channel_t *axivc_publish(uint64_t key, size_t channel_size);
axivc_channel_t *axivc_subscribe(
	uint64_t publisher_vm_id, uint64_t key, int timeout_ms);
void *axivc_mmap(axivc_channel_t *channel, size_t length);
void *axivc_shared_region(axivc_channel_t *channel, size_t *out_size);
int axivc_cache_flush(axivc_channel_t *channel, const void *addr, size_t len);
int axivc_cache_invalidate(axivc_channel_t *channel, const void *addr, size_t len);

int axivc_send(
	axivc_channel_t *channel, const void *buf, size_t len, int timeout_ms);
int axivc_recv(
	axivc_channel_t *channel, void *buf, size_t cap, size_t *out_len,
	int timeout_ms);

int axivc_notify(axivc_channel_t *channel);
int axivc_close(axivc_channel_t *channel);
const char *axivc_strerror(int err);

#ifdef __cplusplus
}
#endif
