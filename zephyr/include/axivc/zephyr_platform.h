#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

	enum axivc_zephyr_role
	{
		AXIVC_ZEPHYR_ROLE_PUBLISHER = 1,
		AXIVC_ZEPHYR_ROLE_SUBSCRIBER = 2,
	};

	struct axivc_zephyr_transport
	{
		enum axivc_zephyr_role role;
		void *region;
		size_t region_size;
		uint64_t publisher_id;
		uint64_t key;
		void *cookie;
	};

	int axivc_zephyr_platform_publish(
		uint64_t key, size_t channel_size, struct axivc_zephyr_transport *out);

	int axivc_zephyr_platform_subscribe(
		uint64_t publisher_vm_id, uint64_t key,
		struct axivc_zephyr_transport *out);

	int axivc_zephyr_platform_notify(struct axivc_zephyr_transport *transport);
	int axivc_zephyr_platform_close(struct axivc_zephyr_transport *transport);
	int axivc_zephyr_platform_wait(
		struct axivc_zephyr_transport *transport, int timeout_ms);
	void axivc_zephyr_platform_flush(const void *addr, size_t len);
	void axivc_zephyr_platform_invalidate(const void *addr, size_t len);

#ifdef __cplusplus
}
#endif
