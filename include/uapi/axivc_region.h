#pragma once

#ifdef __KERNEL__
# include <linux/types.h>
typedef u8 axivc_u8;
typedef u16 axivc_u16;
typedef u32 axivc_u32;
typedef u64 axivc_u64;
#else
# include <stdint.h>
typedef uint8_t axivc_u8;
typedef uint16_t axivc_u16;
typedef uint32_t axivc_u32;
typedef uint64_t axivc_u64;
#endif

#if defined(__GNUC__)
# define AXIVC_ALIGNED(n) __attribute__((aligned(n)))
#else
# define AXIVC_ALIGNED(n)
#endif

#define AXIVC_REGION_MAGIC 0x49564332U
#define AXIVC_REGION_VERSION 2U
#define AXIVC_REGION_FEATURE_SPSC_FIXED_SLOTS 1U
#define AXIVC_SLOT_PAYLOAD_SIZE 48U
#define AXIVC_RING_CAPACITY 16U
#define AXIVC_MESSAGE_KIND_REQUEST 1U
#define AXIVC_MESSAGE_KIND_ACK 2U

struct axivc_region_header {
	axivc_u32 magic;
	axivc_u32 version;
	axivc_u32 header_size;
	axivc_u32 region_size;
	axivc_u32 features;
	axivc_u32 publisher_to_subscriber_offset;
	axivc_u32 subscriber_to_publisher_offset;
	axivc_u32 ring_size;
} AXIVC_ALIGNED(8);

struct axivc_message_slot {
	axivc_u64 sequence;
	axivc_u32 len;
	axivc_u32 kind;
	axivc_u8 payload[AXIVC_SLOT_PAYLOAD_SIZE];
} AXIVC_ALIGNED(64);

struct axivc_ring {
	axivc_u32 direction;
	axivc_u32 capacity;
	axivc_u32 slot_payload_size;
	axivc_u32 head;
	axivc_u32 tail;
	axivc_u32 reserved[3];
	struct axivc_message_slot slots[AXIVC_RING_CAPACITY];
} AXIVC_ALIGNED(64);

struct axivc_region {
	axivc_u64 publisher_id;
	axivc_u64 key;
	struct axivc_region_header header;
	struct axivc_ring publisher_to_subscriber;
	struct axivc_ring subscriber_to_publisher;
} AXIVC_ALIGNED(64);

#define AXIVC_REGION_HEADER_SIZE 32U
#define AXIVC_MESSAGE_SLOT_SIZE 64U
#define AXIVC_RING_SIZE 1088U
#define AXIVC_REGION_PUBLISHER_TO_SUBSCRIBER_OFFSET 64U
#define AXIVC_REGION_SUBSCRIBER_TO_PUBLISHER_OFFSET 1152U
#define AXIVC_REGION_SIZE 2240U
