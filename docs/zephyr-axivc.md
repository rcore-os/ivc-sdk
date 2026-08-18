# Zephyr AXIVC Glue

The Zephyr side exposes the same public C API as Linux:

```c
#include <axivc/axivc.h>

axivc_channel_t *ch = axivc_subscribe(1, 0x100, 1000);
axivc_recv(ch, buf, sizeof(buf), &len, 1000);
axivc_send(ch, "ack", 3, 1000);
axivc_close(ch);
```

## Module Layout

- `zephyr/module.yml`: Zephyr module metadata.
- `zephyr/Kconfig`: module Kconfig entry.
- `zephyr/drivers/virt/axivc`: generic AXIVC protocol glue.
- `zephyr/include/axivc/zephyr_platform.h`: board/SoC hook interface.
- `zephyr/dts/bindings/virt/axvisor,ivc-channel.yaml`: devicetree binding.
- `zephyr/samples/axivc`: publisher, subscriber, and pingpong samples.

## Platform Hooks

The generic driver owns the v2 shared-memory ring protocol. The platform layer
must provide:

- `axivc_zephyr_platform_publish`
- `axivc_zephyr_platform_subscribe`
- `axivc_zephyr_platform_notify`
- `axivc_zephyr_platform_close`
- `axivc_zephyr_platform_wait`
- `axivc_zephyr_platform_flush`
- `axivc_zephyr_platform_invalidate`

These hooks are where a Zephyr port should issue AxVisor hypercalls, map the
returned GPA, wire notify IRQ wakeups, and handle cache maintenance.

The SDK ships weak stub hooks so the module can be added before board support is
ready. The stubs return `-ENOSYS` for publish/subscribe.

## Devicetree

AxVisor exposes IVC channels as:

```dts
ivc-channel@bff00000 {
	compatible = "axvisor,ivc-channel";
	reg = <0x0 0xbff00000 0x0 0x10000>;
	interrupts = <60>;
	axvisor,ivc-version = <1>;
};
```

The current generic layer does not hard-code a specific node instance. The
platform hook may select the node, map its `reg` area, and attach its interrupt.

## Samples

Each sample uses the fixed demo configuration from `include/axivc/demo_config.h`:

```text
AXIVC_DEMO_PUBLISHER_VM_ID = 1
AXIVC_DEMO_CHANNEL_KEY     = 0x100
AXIVC_DEMO_CHANNEL_SIZE    = 64 KiB
AXIVC_DEMO_TIMEOUT_MS      = 1000
```

Build examples after adding `ivc-sdk` as a Zephyr module:

```bash
west build -b qemu_cortex_a53 zephyr/samples/axivc/publisher
west build -b qemu_cortex_a53 zephyr/samples/axivc/subscriber
west build -b qemu_cortex_a53 zephyr/samples/axivc/pingpong
```

For SDK-side validation, the repository provides a wrapper that checks the local
Zephyr source path before each build:

```bash
make zephyr-samples
make zephyr-publisher
make zephyr-subscriber
make zephyr-pingpong
```

The wrapper uses:

```text
ZEPHYR_BASE=.deps/zephyr
ZEPHYR_REPO_URL=https://github.com/zephyrproject-rtos/zephyr.git
ZEPHYR_REF=30bef2a126198f73ecc1f8a90590579e03379b18
ZEPHYR_PATCH_DIR=patches/zephyr
ZEPHYR_APPLY_PATCHES=1
ZEPHYR_SDK_DIR=.deps/zephyr-sdk
ZEPHYR_SDK_URL=https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v1.0.1/toolchain_gnu_linux-x86_64_aarch64-zephyr-elf.tar.xz
```

If `ZEPHYR_BASE` already contains a valid Zephyr tree, it is reused. If the path
does not exist, or exists as an empty directory, Zephyr is fetched from
`ZEPHYR_REPO_URL` and checked out at `ZEPHYR_REF`. By default, `ZEPHYR_BASE`
points to `.deps/zephyr` inside `ivc-sdk`, so sample builds do not require a
pre-existing external checkout.

The same rule applies to the Zephyr toolchain. By default, the wrapper expects
`.deps/zephyr-sdk/bin/aarch64-zephyr-elf-gcc`; if it is missing, the aarch64
Zephyr SDK toolchain archive is downloaded and extracted into `.deps/zephyr-sdk`.
Patches under `patches/zephyr/` are applied once and tracked with stamps in the
Zephyr source tree.

Other common overrides:

```bash
ZEPHYR_BOARD=qemu_cortex_a53 \
ZEPHYR_BUILD_ROOT=/tmp/ivc-sdk-zephyr \
make zephyr-publisher
```
