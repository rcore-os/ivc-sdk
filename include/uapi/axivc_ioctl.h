#pragma once

#include "axivc_region.h"

#ifdef __KERNEL__
# include <linux/ioctl.h>
#else
# include <sys/ioctl.h>
#endif

#define AXIVC_MAX_DEV_NAME_LENGTH 64U

typedef struct ivc_publish_arg {
	axivc_u64 channel_key;
	axivc_u64 channel_size;
	char device_name[AXIVC_MAX_DEV_NAME_LENGTH];
} ivc_publish_arg_t, *ivc_publish_arg_p;

typedef struct ivc_subscribe_arg {
	axivc_u64 target_publisher_id;
	axivc_u64 channel_key;
	char device_name[AXIVC_MAX_DEV_NAME_LENGTH];
} ivc_subscribe_arg_t, *ivc_subscribe_arg_p;

typedef struct ivc_cache_op_arg {
	axivc_u64 addr;
	axivc_u64 size;
} ivc_cache_op_arg_t, *ivc_cache_op_arg_p;

#define IVC_PUBLISH_CHANNEL _IOW(0, 0, ivc_publish_arg_t)
#define IVC_UNPUBLISH_CHANNEL _IOW(0, 1, ivc_publish_arg_t)
#define IVC_SUBSCRIBE_CHANNEL _IOW(0, 2, ivc_subscribe_arg_t)
#define IVC_UNSUBSCRIBE_CHANNEL _IOW(0, 3, ivc_subscribe_arg_t)
#define IVC_CACHE_FLUSH _IOW(0, 4, ivc_cache_op_arg_t)
#define IVC_CACHE_INVALIDATE _IOW(0, 5, ivc_cache_op_arg_t)
