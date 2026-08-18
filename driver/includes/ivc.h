#pragma once

#include <linux/types.h>

#include <axivc/internal/dev.h>
#include <axivc/internal/ioctl_args.h>

#define MAX_VDEVS 16

int init_ivc_devices(void);
void uninit_ivc_devices(void);
