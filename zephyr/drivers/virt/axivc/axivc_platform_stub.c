#include <axivc/zephyr_platform.h>

#include <errno.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

__weak int axivc_zephyr_platform_publish(
	uint64_t key, size_t channel_size, struct axivc_zephyr_transport *out)
{
	ARG_UNUSED(key);
	ARG_UNUSED(channel_size);
	ARG_UNUSED(out);
	return -ENOSYS;
}

__weak int axivc_zephyr_platform_subscribe(
	uint64_t publisher_vm_id, uint64_t key, struct axivc_zephyr_transport *out)
{
	ARG_UNUSED(publisher_vm_id);
	ARG_UNUSED(key);
	ARG_UNUSED(out);
	return -ENOSYS;
}

__weak int
axivc_zephyr_platform_notify(struct axivc_zephyr_transport *transport)
{
	ARG_UNUSED(transport);
	return 0;
}

__weak int axivc_zephyr_platform_close(struct axivc_zephyr_transport *transport)
{
	ARG_UNUSED(transport);
	return 0;
}

__weak int axivc_zephyr_platform_wait(
	struct axivc_zephyr_transport *transport, int timeout_ms)
{
	ARG_UNUSED(transport);
	if (timeout_ms == 0)
		return -ETIMEDOUT;
	k_sleep(K_MSEC(CONFIG_AXIVC_FALLBACK_POLL_MS));
	return 0;
}

__weak void axivc_zephyr_platform_flush(const void *addr, size_t len)
{
	ARG_UNUSED(addr);
	ARG_UNUSED(len);
}

__weak void axivc_zephyr_platform_invalidate(const void *addr, size_t len)
{
	ARG_UNUSED(addr);
	ARG_UNUSED(len);
}
