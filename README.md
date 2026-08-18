# ivc-sdk

AXIVC SDK provides the Linux user API, examples, UAPI headers, and kernel driver for AxVisor inter-VM shared-memory communication.

## Layout

- `include/axivc/`: public C SDK headers.
- `include/axivc/internal/`: headers shared by the library and driver.
- `include/uapi/`: stable ABI headers shared with other guests and runtimes.
- `src/`: `libaxivc` implementation.
- `examples/`: fixed-configuration sample tools: `axivc-pub`, `axivc-sub`, and `axivc-pingpong`.
- `driver/`: Linux kernel driver that provides `/dev/axivc`.
- `zephyr/`: Zephyr module glue and samples.
- `tests/`: ABI/layout checks.
- `docs/`: design and ABI documents.

## Build

```bash
make CROSS=aarch64-linux-musl- all
make check HOSTCC=cc
```

Build outputs are written to `build/`:

- `build/libaxivc.a`
- `build/libaxivc.so`
- `build/axivc.pc`
- `build/examples/axivc-pub`
- `build/examples/axivc-sub`
- `build/examples/axivc-pingpong`

## Install

```bash
make install PREFIX=/usr/local
```

Applications can then build with:

```bash
gcc app.c $(pkg-config --cflags --libs axivc) -o app
```

## Zephyr Module

Add this repository as a Zephyr module, then enable:

```text
CONFIG_AXIVC=y
```

The generic Zephyr implementation lives in `zephyr/drivers/virt/axivc`. Board or
SoC code must provide the hooks declared in
`zephyr/include/axivc/zephyr_platform.h` for AxVisor hypercalls, GPA mapping,
peer notification, and cache maintenance. Until those hooks are implemented,
the default weak hooks return `-ENOSYS`.

Samples are available under:

- `zephyr/samples/axivc/publisher`
- `zephyr/samples/axivc/subscriber`
- `zephyr/samples/axivc/pingpong`

Build all Zephyr samples with:

```bash
make zephyr-samples
```

`scripts/build-zephyr-sample.sh` checks `ZEPHYR_BASE` before every build. If the
path does not contain a Zephyr source tree, the script fetches Zephyr from
`ZEPHYR_REPO_URL` into that local path, checks out `ZEPHYR_REF`, and then builds
with the default `python3`.

The Zephyr toolchain is also local to this repository by default. If
`.deps/zephyr-sdk/bin/aarch64-zephyr-elf-gcc` is missing, the build wrapper
downloads the aarch64 Zephyr SDK toolchain archive into `.deps/zephyr-sdk`. This
is much smaller than the full Zephyr SDK GNU bundle and avoids relying on a
toolchain from another local checkout.

Zephyr patches under `patches/zephyr/` are applied automatically to the local
Zephyr source tree. Set `ZEPHYR_APPLY_PATCHES=0` to disable that for an
already-patched external tree.

Useful overrides:

```bash
make zephyr-publisher
make zephyr-subscriber
make zephyr-pingpong

ZEPHYR_BASE=/opt/src/zephyr make zephyr-publisher
ZEPHYR_REPO_URL=https://github.com/zephyrproject-rtos/zephyr.git \
ZEPHYR_REF=30bef2a126198f73ecc1f8a90590579e03379b18 \
make zephyr-samples
```

## Manual Rootfs Test

`ivc-sdk` can build and stage the files needed for manual AxVisor/QEMU testing:

```bash
make artifacts KDIR=/path/to/target/linux/build
make stage-rootfs
```

The staged rootfs overlay is written to `dist/rootfs/`. Copy it into a mounted
AxVisor Linux rootfs with:

```bash
sudo cp -a dist/rootfs/* /mnt/axvisor-rootfs/
```

See `docs/manual-rootfs-qemu-test.md` for the full manual workflow.
