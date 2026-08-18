# Manual Rootfs QEMU Test

This workflow builds AXIVC test artifacts inside `ivc-sdk`, stages them into a
rootfs-shaped directory, and lets the developer copy that tree into an AxVisor
Linux rootfs manually.

## Build Artifacts

Build Linux user programs, the Linux driver, and Zephyr test images:

```bash
make artifacts \
  CROSS=aarch64-linux-musl- \
  KERNEL_CROSS_COMPILE=aarch64-linux-gnu- \
  KDIR=/path/to/target/linux/build
```

`KDIR` must point to the kernel build tree used by the Linux guest that will run
inside QEMU. Otherwise `axvisor.ko` may build but fail to load because of a
kernel version or configuration mismatch.

`KDIR` is not the rootfs path. It is the prepared Linux kernel build directory
for the target guest kernel. A valid `KDIR` normally contains files such as
`Makefile`, `.config`, `Module.symvers`, and `include/generated/utsrelease.h`.
The driver target requires it explicitly so the build does not accidentally use
the host machine's kernel headers.

Zephyr sources and the Zephyr SDK aarch64 toolchain are cached under `.deps/` by
default:

```text
.deps/zephyr
.deps/zephyr-sdk
```

If either path is missing, the Zephyr build wrapper fetches it before building.
This keeps the Zephyr part of the SDK independent from other local repositories.
Patches under `patches/zephyr/` are applied automatically to the local Zephyr
source tree so the generated image uses the same AxVisor-related Zephyr changes
as the image repository.

Useful partial builds:

```bash
make all CROSS=aarch64-linux-musl-
make driver KDIR=/path/to/target/linux/build
make zephyr-samples
```

## Stage Rootfs Files

After the artifacts are built, create a directory that can be copied directly
into the target rootfs:

```bash
make stage-rootfs
```

The staging script checks ELF files for AArch64 by default. If you intentionally
stage files for another architecture, override the check:

```bash
STAGE_ELF_ARCH=x86-64 make stage-rootfs
```

The default staging tree is:

```text
dist/rootfs/
├── opt/ivc-sdk/zephyr/
│   ├── publisher/zephyr.elf
│   ├── subscriber/zephyr.elf
│   └── pingpong/zephyr.elf
├── root/ivc-sdk/axvisor.ko
├── root/ivc-sdk/README-test.txt
├── usr/bin/axivc-pingpong
├── usr/bin/axivc-pub
├── usr/bin/axivc-sub
└── usr/lib/libaxivc.so
```

The Zephyr directories also include `zephyr.bin`, `zephyr.map`, and
`zephyr.config` when those files are produced by the Zephyr build.

## Copy Into Rootfs

Mount the AxVisor Linux rootfs manually, copy the staged files, then unmount:

```bash
sudo mkdir -p /mnt/axvisor-rootfs
sudo mount -o loop /path/to/rootfs.ext4 /mnt/axvisor-rootfs
sudo cp -a dist/rootfs/* /mnt/axvisor-rootfs/
sync
sudo umount /mnt/axvisor-rootfs
```

If the rootfs image contains partitions, attach it with `losetup -P` and mount
the correct partition device instead of mounting the image file directly.

## QEMU Guest Test

After QEMU boots the Linux guest, load the driver and run one of the fixed
configuration test programs:

```bash
insmod /root/ivc-sdk/axvisor.ko
axivc-pub
axivc-sub
axivc-pingpong
```

The demo programs use the fixed IDs and channel key from
`include/axivc/demo_config.h`, so no command-line channel parameters are needed.

Zephyr images are copied into `/opt/ivc-sdk/zephyr/` for manual selection by the
AxVisor/QEMU configuration under test.
