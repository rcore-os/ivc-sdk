# AXIVC v2 ABI

AXIVC v2 is the fixed-slot shared-memory protocol used by AxVisor IVC channels.
The public C ABI is defined in:

- `include/uapi/axivc_region.h`
- `include/uapi/axivc_ioctl.h`
- `include/uapi/axivc_error.h`

## Channel Model

One v2 channel has one publisher and one subscriber. AxVisor allocates one
shared-memory region and maps it into both guests. The publisher initializes the
protocol region after `IVC_PUBLISH_CHANNEL`; the subscriber validates the same
region after `IVC_SUBSCRIBE_CHANNEL`.

The current protocol is SPSC:

- ring A: publisher to subscriber
- ring B: subscriber to publisher

## Region Layout

All multi-byte fields are stored in guest-native little-endian format on the
currently supported targets.

```c
struct axivc_region {
    axivc_u64 publisher_id;
    axivc_u64 key;
    struct axivc_region_header header;
    struct axivc_ring publisher_to_subscriber;
    struct axivc_ring subscriber_to_publisher;
} AXIVC_ALIGNED(64);
```

Stable layout constants:

| Item | Value |
| --- | --- |
| `AXIVC_REGION_MAGIC` | `0x49564332` |
| `AXIVC_REGION_VERSION` | `2` |
| `AXIVC_SLOT_PAYLOAD_SIZE` | `48` |
| `AXIVC_RING_CAPACITY` | `16` |
| `sizeof(struct axivc_region_header)` | `32` |
| `sizeof(struct axivc_message_slot)` | `64` |
| `sizeof(struct axivc_ring)` | `1088` |
| `offsetof(struct axivc_region, publisher_to_subscriber)` | `64` |
| `offsetof(struct axivc_region, subscriber_to_publisher)` | `1152` |
| `sizeof(struct axivc_region)` | `2240` |

## Message Slot

Each ring contains 16 fixed-size slots:

```c
struct axivc_message_slot {
    axivc_u64 sequence;
    axivc_u32 len;
    axivc_u32 kind;
    axivc_u8 payload[48];
} AXIVC_ALIGNED(64);
```

Message kinds:

| Kind | Value |
| --- | --- |
| `AXIVC_MESSAGE_KIND_REQUEST` | `1` |
| `AXIVC_MESSAGE_KIND_ACK` | `2` |

The producer writes the slot payload and metadata before publishing the new
tail. The consumer observes the tail before copying the slot and then publishes
the new head.

## UAPI ioctls

`/dev/axivc` accepts:

```c
IVC_PUBLISH_CHANNEL
IVC_UNPUBLISH_CHANNEL
IVC_SUBSCRIBE_CHANNEL
IVC_UNSUBSCRIBE_CHANNEL
```

`ivc_publish_arg_t` and `ivc_subscribe_arg_t` are both 80 bytes. On publish or
subscribe success, the driver writes a guest device path into `device_name`.

## Limitations

- One publisher and one subscriber per channel.
- One producer and one consumer per ring.
- Payload is limited to 48 bytes per slot.
- The v2 layout fits in one 4 KiB page; extra channel memory is reserved for
  future protocol versions.
- Large shared-memory buffers should be added in a future v3 layout using a
  control ring plus data area.

## Validation

Run the C layout test from the `ivc-sdk` repository root:

```bash
make check-uapi
```

Run the Rust protocol tests from `tgoskits`:

```bash
cargo test -p axivc
```
