#include <stddef.h>
#include <stdio.h>

#include <uapi/axivc_ioctl.h>
#include <uapi/axivc_region.h>

#define CHECK_EQ(name, actual, expected)                                      \
	do {                                                                  \
		if ((actual) != (expected)) {                                  \
			fprintf(stderr, "%s: got %zu, expected %zu\n", name,   \
				(size_t)(actual), (size_t)(expected));          \
			return 1;                                             \
		}                                                             \
	} while (0)

_Static_assert(sizeof(struct axivc_region_header) == AXIVC_REGION_HEADER_SIZE,
	"axivc_region_header size changed");
_Static_assert(sizeof(struct axivc_message_slot) == AXIVC_MESSAGE_SLOT_SIZE,
	"axivc_message_slot size changed");
_Static_assert(sizeof(struct axivc_ring) == AXIVC_RING_SIZE,
	"axivc_ring size changed");
_Static_assert(sizeof(struct axivc_region) == AXIVC_REGION_SIZE,
	"axivc_region size changed");
_Static_assert(
	offsetof(struct axivc_region, publisher_to_subscriber) ==
		AXIVC_REGION_PUBLISHER_TO_SUBSCRIBER_OFFSET,
	"publisher_to_subscriber offset changed");
_Static_assert(
	offsetof(struct axivc_region, subscriber_to_publisher) ==
		AXIVC_REGION_SUBSCRIBER_TO_PUBLISHER_OFFSET,
	"subscriber_to_publisher offset changed");
_Static_assert(sizeof(ivc_publish_arg_t) == 80,
	"ivc_publish_arg_t size changed");
_Static_assert(sizeof(ivc_subscribe_arg_t) == 80,
	"ivc_subscribe_arg_t size changed");

int main(void)
{
	CHECK_EQ("magic", AXIVC_REGION_MAGIC, 0x49564332U);
	CHECK_EQ("version", AXIVC_REGION_VERSION, 2U);
	CHECK_EQ("features", AXIVC_REGION_FEATURE_SPSC_FIXED_SLOTS, 1U);
	CHECK_EQ("slot_payload_size", AXIVC_SLOT_PAYLOAD_SIZE, 48U);
	CHECK_EQ("ring_capacity", AXIVC_RING_CAPACITY, 16U);
	CHECK_EQ("request_kind", AXIVC_MESSAGE_KIND_REQUEST, 1U);
	CHECK_EQ("ack_kind", AXIVC_MESSAGE_KIND_ACK, 2U);

	puts("axivc region ABI layout ok");
	return 0;
}
