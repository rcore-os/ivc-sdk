#include <axivc/axivc.h>

#include <axivc/internal/dev.h>
#include <axivc/internal/ioctl_args.h>
#include <uapi/axivc_region.h>

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

enum axivc_channel_role
{
	AXIVC_CHANNEL_PUBLISHER = 1,
	AXIVC_CHANNEL_SUBSCRIBER = 2,
};

struct axivc_channel
{
	enum axivc_channel_role role;
	int manager_fd;
	int channel_fd;
	union
	{
		ivc_publish_arg_t publish;
		ivc_subscribe_arg_t subscribe;
	} arg;
};

static int axivc_errno_result(int err)
{
	errno = err;
	return -err;
}

static long long axivc_now_ms(void)
{
	struct timespec ts;

	if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
		return 0;
	return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

static int axivc_should_retry(long long start_ms, int timeout_ms)
{
	if (timeout_ms < 0)
		return 1;
	if (timeout_ms == 0)
		return 0;
	return axivc_now_ms() - start_ms < timeout_ms;
}

static int axivc_open_manager(void) { return open(IVC_DEV_PATH, O_RDWR); }

static void axivc_free_channel(axivc_channel_t *channel)
{
	if (!channel)
		return;
	if (channel->channel_fd >= 0)
		close(channel->channel_fd);
	if (channel->manager_fd >= 0)
		close(channel->manager_fd);
	free(channel);
}

axivc_channel_t *axivc_publish(uint64_t key, size_t channel_size)
{
	axivc_channel_t *channel = calloc(1, sizeof(*channel));

	if (!channel)
		return NULL;
	channel->role = AXIVC_CHANNEL_PUBLISHER;
	channel->manager_fd = -1;
	channel->channel_fd = -1;
	channel->arg.publish.channel_key = key;
	channel->arg.publish.channel_size = channel_size;

	channel->manager_fd = axivc_open_manager();
	if (channel->manager_fd < 0)
		goto fail;
	if (ioctl(channel->manager_fd, IVC_PUBLISH_CHANNEL, &channel->arg.publish) <
		0)
		goto fail;
	channel->channel_fd = open(channel->arg.publish.device_name, O_RDWR);
	if (channel->channel_fd < 0)
		goto fail_unpublish;
	return channel;

fail_unpublish:
	ioctl(channel->manager_fd, IVC_UNPUBLISH_CHANNEL, &channel->arg.publish);
fail:
	axivc_free_channel(channel);
	return NULL;
}

axivc_channel_t *
axivc_subscribe(uint64_t publisher_vm_id, uint64_t key, int timeout_ms)
{
	long long start_ms = axivc_now_ms();
	axivc_channel_t *channel = calloc(1, sizeof(*channel));

	if (!channel)
		return NULL;
	channel->role = AXIVC_CHANNEL_SUBSCRIBER;
	channel->manager_fd = -1;
	channel->channel_fd = -1;
	channel->arg.subscribe.target_publisher_id = publisher_vm_id;
	channel->arg.subscribe.channel_key = key;

	channel->manager_fd = axivc_open_manager();
	if (channel->manager_fd < 0)
		goto fail;

	do
	{
		if (ioctl(
				channel->manager_fd, IVC_SUBSCRIBE_CHANNEL,
				&channel->arg.subscribe) == 0)
			goto subscribed;
		usleep(1000);
	} while (axivc_should_retry(start_ms, timeout_ms));

	errno = ETIMEDOUT;
	goto fail;

subscribed:
	channel->channel_fd = open(channel->arg.subscribe.device_name, O_RDWR);
	if (channel->channel_fd < 0)
		goto fail_unsubscribe;
	return channel;

fail_unsubscribe:
	ioctl(
		channel->manager_fd, IVC_UNSUBSCRIBE_CHANNEL, &channel->arg.subscribe);
fail:
	axivc_free_channel(channel);
	return NULL;
}

int axivc_send(
	axivc_channel_t *channel, const void *buf, size_t len, int timeout_ms)
{
	long long start_ms = axivc_now_ms();
	ssize_t ret;

	if (!channel || channel->channel_fd < 0 || !buf)
		return axivc_errno_result(EINVAL);
	if (len > AXIVC_SLOT_PAYLOAD_SIZE)
		return axivc_errno_result(EMSGSIZE);

	do
	{
		ret = write(channel->channel_fd, buf, len);
		if (ret == (ssize_t)len)
			return 0;
		if (ret >= 0)
			return axivc_errno_result(EIO);
		if (errno != EAGAIN)
			return -errno;
		usleep(1000);
	} while (axivc_should_retry(start_ms, timeout_ms));

	return axivc_errno_result(ETIMEDOUT);
}

int axivc_recv(
	axivc_channel_t *channel, void *buf, size_t cap, size_t *out_len,
	int timeout_ms)
{
	long long start_ms = axivc_now_ms();
	ssize_t ret;

	if (!channel || channel->channel_fd < 0 || !buf || !out_len)
		return axivc_errno_result(EINVAL);

	do
	{
		ret = read(channel->channel_fd, buf, cap);
		if (ret > 0)
		{
			*out_len = ret;
			return 0;
		}
		if (ret < 0)
		{
			if (errno != EAGAIN)
				return -errno;
		}
		usleep(1000);
	} while (axivc_should_retry(start_ms, timeout_ms));

	return axivc_errno_result(ETIMEDOUT);
}

int axivc_notify(axivc_channel_t *channel)
{
	if (!channel || channel->channel_fd < 0)
		return axivc_errno_result(EINVAL);
	return 0;
}

void *axivc_mmap(axivc_channel_t *channel, size_t length)
{
	if (!channel || channel->channel_fd < 0 || length == 0)
	{
		errno = EINVAL;
		return MAP_FAILED;
	}
	return mmap(NULL, length, PROT_READ | PROT_WRITE, MAP_SHARED,
		    channel->channel_fd, 0);
}

void *axivc_shared_region(axivc_channel_t *channel, size_t *out_size)
{
	(void)channel;
	if (out_size)
		*out_size = 0;
	errno = ENOSYS;
	return NULL;
}

static int axivc_cache_op(
	axivc_channel_t *channel, unsigned long request, const void *addr, size_t len)
{
	ivc_cache_op_arg_t arg;

	if (!channel || channel->channel_fd < 0 || !addr)
		return axivc_errno_result(EINVAL);
	if (len == 0)
		return 0;
	arg.addr = (uint64_t)(uintptr_t)addr;
	arg.size = len;
	if (ioctl(channel->channel_fd, request, &arg) < 0)
		return -errno;
	return 0;
}

int axivc_cache_flush(axivc_channel_t *channel, const void *addr, size_t len)
{
	return axivc_cache_op(channel, IVC_CACHE_FLUSH, addr, len);
}

int axivc_cache_invalidate(axivc_channel_t *channel, const void *addr, size_t len)
{
	return axivc_cache_op(channel, IVC_CACHE_INVALIDATE, addr, len);
}

int axivc_close(axivc_channel_t *channel)
{
	int ret = 0;

	if (!channel)
		return axivc_errno_result(EINVAL);

	if (channel->channel_fd >= 0)
	{
		if (close(channel->channel_fd) < 0)
			ret = -errno;
		channel->channel_fd = -1;
	}

	if (channel->manager_fd >= 0)
	{
		if (channel->role == AXIVC_CHANNEL_PUBLISHER)
		{
			if (ioctl(
					channel->manager_fd, IVC_UNPUBLISH_CHANNEL,
					&channel->arg.publish) < 0 &&
				ret == 0)
				ret = -errno;
		}
		else
		{
			if (ioctl(
					channel->manager_fd, IVC_UNSUBSCRIBE_CHANNEL,
					&channel->arg.subscribe) < 0 &&
				ret == 0)
				ret = -errno;
		}
		close(channel->manager_fd);
		channel->manager_fd = -1;
	}

	free(channel);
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
	case EIO:
		return "I/O error";
	default:
		return strerror(code);
	}
}
