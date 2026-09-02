#include <axivc/zephyr_platform.h>

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <zephyr/cache.h>
#include <zephyr/kernel.h>
#include <zephyr/kernel/mm.h>
#include <zephyr/sys/util.h>

#include <uapi/axivc_region.h>

enum axivc_hvc_fid
{
	AXIVC_HVC_PUBLISH_CHANNEL = 3,
	AXIVC_HVC_SUBSCRIBE_CHANNEL = 4,
	AXIVC_HVC_UNPUBLISH_CHANNEL = 5,
	AXIVC_HVC_UNSUBSCRIBE_CHANNEL = 6,
	AXIVC_HVC_NOTIFY = 7,
};

#define AXIVC_NOTIFY_PEER UINT64_MAX

struct axivc_hvc_output
{
	uintptr_t shm_base;
	uintptr_t shm_size;
};

K_MUTEX_DEFINE(axivc_hvc_lock);
static struct axivc_hvc_output hvc_output __aligned(64);

static uint64_t axivc_hvc_call(
	uint64_t fid, uint64_t arg0, uint64_t arg1, uint64_t arg2, uint64_t arg3,
	uint64_t arg4, uint64_t arg5)
{
	register uint64_t x0 __asm__("x0") = fid;
	register uint64_t x1 __asm__("x1") = arg0;
	register uint64_t x2 __asm__("x2") = arg1;
	register uint64_t x3 __asm__("x3") = arg2;
	register uint64_t x4 __asm__("x4") = arg3;
	register uint64_t x5 __asm__("x5") = arg4;
	register uint64_t x6 __asm__("x6") = arg5;

	__asm__ volatile("hvc #0\n"
			 "nop"
			 : "+r"(x0)
			 : "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5),
			   "r"(x6)
			 : "memory");

	return x0;
}

static uintptr_t output_phys_addr(void *ptr)
{
	return k_mem_phys_addr(ptr);
}

static int hvc_status_to_errno(uint64_t status)
{
	if (status == 0)
		return 0;
	return -EIO;
}

static void *map_shared_region(uintptr_t shm_base, size_t shm_size)
{
	uint8_t *virt = NULL;

	if (shm_base == 0 || shm_size == 0)
		return NULL;

	k_mem_map_phys_bare(
		&virt, shm_base, shm_size, K_MEM_PERM_RW | K_MEM_CACHE_WB);
	return virt;
}

static void unmap_shared_region(void *virt, size_t size)
{
	if (virt && size > 0)
		k_mem_unmap_phys_bare(virt, size);
}

static int finish_open(
	struct axivc_zephyr_transport *out, enum axivc_zephyr_role role,
	uint64_t publisher_id, uint64_t key, uintptr_t shm_base, size_t shm_size)
{
	void *region = map_shared_region(shm_base, shm_size);
	uint64_t resolved_publisher_id = publisher_id;

	if (!region)
		return -ENOMEM;
	if (role == AXIVC_ZEPHYR_ROLE_PUBLISHER)
	{
		struct axivc_region *ivc_region = region;

		axivc_zephyr_platform_invalidate(
			&ivc_region->publisher_id, sizeof(ivc_region->publisher_id));
		resolved_publisher_id = ivc_region->publisher_id;
		if (!resolved_publisher_id)
		{
			unmap_shared_region(region, shm_size);
			return -EPROTO;
		}
	}

	memset(out, 0, sizeof(*out));
	out->role = role;
	out->region = region;
	out->region_size = shm_size;
	out->publisher_id = resolved_publisher_id;
	out->key = key;
	return 0;
}

int axivc_zephyr_platform_publish(
	uint64_t key, size_t channel_size, struct axivc_zephyr_transport *out)
{
	int ret;
	uint64_t status;
	uintptr_t shm_base;
	size_t shm_size;

	if (!out || channel_size == 0)
		return -EINVAL;

	k_mutex_lock(&axivc_hvc_lock, K_FOREVER);
	memset(&hvc_output, 0, sizeof(hvc_output));
	hvc_output.shm_size = channel_size;
	axivc_zephyr_platform_flush(&hvc_output, sizeof(hvc_output));

	status = axivc_hvc_call(
		AXIVC_HVC_PUBLISH_CHANNEL, key, output_phys_addr(&hvc_output.shm_base),
		output_phys_addr(&hvc_output.shm_size), 0, 0, 0);
	axivc_zephyr_platform_invalidate(&hvc_output, sizeof(hvc_output));

	shm_base = hvc_output.shm_base;
	shm_size = hvc_output.shm_size;
	k_mutex_unlock(&axivc_hvc_lock);

	ret = hvc_status_to_errno(status);
	if (ret < 0)
		return ret;

	ret = finish_open(
		out, AXIVC_ZEPHYR_ROLE_PUBLISHER, 0, key, shm_base, shm_size);
	if (ret < 0)
		axivc_hvc_call(AXIVC_HVC_UNPUBLISH_CHANNEL, key, 0, 0, 0, 0, 0);
	return ret;
}

int axivc_zephyr_platform_subscribe(
	uint64_t publisher_vm_id, uint64_t key,
	struct axivc_zephyr_transport *out)
{
	int ret;
	uint64_t status;
	uintptr_t shm_base;
	size_t shm_size;

	if (!out)
		return -EINVAL;

	k_mutex_lock(&axivc_hvc_lock, K_FOREVER);
	memset(&hvc_output, 0, sizeof(hvc_output));
	axivc_zephyr_platform_flush(&hvc_output, sizeof(hvc_output));

	status = axivc_hvc_call(
		AXIVC_HVC_SUBSCRIBE_CHANNEL, publisher_vm_id, key,
		output_phys_addr(&hvc_output.shm_base),
		output_phys_addr(&hvc_output.shm_size), 0, 0);
	axivc_zephyr_platform_invalidate(&hvc_output, sizeof(hvc_output));

	shm_base = hvc_output.shm_base;
	shm_size = hvc_output.shm_size;
	k_mutex_unlock(&axivc_hvc_lock);

	ret = hvc_status_to_errno(status);
	if (ret < 0)
		return ret;

	ret = finish_open(
		out, AXIVC_ZEPHYR_ROLE_SUBSCRIBER, publisher_vm_id, key, shm_base,
		shm_size);
	if (ret < 0)
		axivc_hvc_call(
			AXIVC_HVC_UNSUBSCRIBE_CHANNEL, publisher_vm_id, key, 0, 0, 0,
			0);
	return ret;
}

int axivc_zephyr_platform_notify(struct axivc_zephyr_transport *transport)
{
	uint64_t target_vm_id;

	if (!transport)
		return -EINVAL;

	if (transport->role == AXIVC_ZEPHYR_ROLE_SUBSCRIBER)
		target_vm_id = transport->publisher_id;
	else if (transport->role == AXIVC_ZEPHYR_ROLE_PUBLISHER)
		target_vm_id = AXIVC_NOTIFY_PEER;
	else
		return 0;

	return hvc_status_to_errno(axivc_hvc_call(
		AXIVC_HVC_NOTIFY, transport->publisher_id, transport->key,
		target_vm_id, 0, 0, 0));
}

int axivc_zephyr_platform_close(struct axivc_zephyr_transport *transport)
{
	int ret = 0;

	if (!transport)
		return -EINVAL;

	if (transport->role == AXIVC_ZEPHYR_ROLE_PUBLISHER)
		ret = hvc_status_to_errno(axivc_hvc_call(
			AXIVC_HVC_UNPUBLISH_CHANNEL, transport->key, 0, 0, 0, 0, 0));
	else if (transport->role == AXIVC_ZEPHYR_ROLE_SUBSCRIBER)
		ret = hvc_status_to_errno(axivc_hvc_call(
			AXIVC_HVC_UNSUBSCRIBE_CHANNEL, transport->publisher_id,
			transport->key, 0, 0, 0, 0));

	unmap_shared_region(transport->region, transport->region_size);
	memset(transport, 0, sizeof(*transport));
	return ret;
}

int axivc_zephyr_platform_wait(
	struct axivc_zephyr_transport *transport, int timeout_ms)
{
	ARG_UNUSED(transport);

	if (timeout_ms == 0)
		return -ETIMEDOUT;
	k_sleep(K_MSEC(CONFIG_AXIVC_FALLBACK_POLL_MS));
	return 0;
}

void axivc_zephyr_platform_flush(const void *addr, size_t len)
{
	if (addr && len > 0)
		(void)sys_cache_data_flush_range((void *)addr, len);
}

void axivc_zephyr_platform_invalidate(const void *addr, size_t len)
{
	if (addr && len > 0)
		(void)sys_cache_data_invd_range((void *)addr, len);
}
