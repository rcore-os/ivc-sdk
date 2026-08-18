#pragma once

#define IVC_DEV_NAME    "axivc"

#define IVC_PUBLISHER_DEV_NAME_PREFIX   "axivc_publisher_"
#define IVC_SUBSCRIBER_DEV_NAME_PREFIX  "axivc_subscriber_"

#ifndef AXIVC_MAX_DEV_NAME_LENGTH
# define AXIVC_MAX_DEV_NAME_LENGTH 64U
#endif

#define MAX_IVC_DEV_NAME_LENGTH  AXIVC_MAX_DEV_NAME_LENGTH

#define DEV_PATH_PREFIX "/dev/"
#define IVC_DEV_PATH (DEV_PATH_PREFIX IVC_DEV_NAME)
