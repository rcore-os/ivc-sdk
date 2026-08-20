# ivc-sdk

`ivc-sdk` 提供 AxVisor 虚拟机间共享内存通信所需的 Linux 用户态 API、示例程序、UAPI 头文件、Zephyr 胶水代码以及 Linux 内核驱动。

## 代码结构

- `include/axivc/`：公开的 C SDK 头文件。
- `include/axivc/internal/`：用户态库和驱动共同使用的内部头文件。
- `include/uapi/`：和其他客户机、运行时共享的稳定 ABI 头文件。
- `src/`：`libaxivc` 实现。
- `examples/`：固定配置的示例工具，包括 `axivc-pub`、`axivc-sub` 和 `axivc-pingpong`。
- `driver/`：Linux 内核驱动，提供 `/dev/axivc`。
- `zephyr/`：Zephyr 模块胶水代码和示例。
- `tests/`：ABI 和结构布局检查。
- `docs/`：设计文档和 ABI 文档。

## 基础构建

```bash
make CROSS=aarch64-linux-musl- all
make check HOSTCC=cc
```

## 文档

- [AXIVC SDK 架构与用户态使用指南](docs/architecture-and-user-guide.md)：介绍整体架构层次、Linux/Zephyr 调用链、共享内存 ABI 和用户态 API 使用方式。
- [AXIVC v2 ABI](docs/axivc-v2-abi.md)：说明共享内存区域、ring 和 slot 的稳定 ABI。
- [Zephyr AXIVC Glue](docs/zephyr-axivc.md)：说明 Zephyr 模块、平台 hook 和示例构建方式。
- [手动 rootfs/QEMU 测试](docs/manual-rootfs-qemu-test.md)：说明如何整理 rootfs 覆盖目录并手动测试。

构建产物会输出到 `build/`：

- `build/libaxivc.a`
- `build/libaxivc.so`
- `build/axivc.pc`
- `build/examples/axivc-pub`
- `build/examples/axivc-sub`
- `build/examples/axivc-pingpong`

## Orange Pi 5 Plus 硬件构建与测试流程

本流程用于在 Orange Pi 5 Plus 上构建并测试 Linux 客户机和 Zephyr 客户机之间的 AXIVC 通信。需要构建的内容包括 Linux 用户态程序、Linux 内核驱动以及 Zephyr 客户机镜像。

板子运行时需要以下文件：

- `/root/axvisor.ko`：Linux 客户机中使用的 `/dev/axivc` 内核模块。
- `/root/axivc-pub`：Linux 客户机中使用的发布端示例程序。
- `/guest/linux/orangepi-5-plus`：Linux 客户机内核镜像。
- `/guest/linux/initramfs.cpio`：Linux 客户机 initramfs。
- `/guest/zephyr/zephyr.bin`：Zephyr 订阅端客户机镜像。

`ivc-sdk` 会构建 Linux 客户机内核镜像、`axvisor.ko`、Linux 用户态程序和 Zephyr 镜像。Linux 客户机的 `initramfs.cpio` 是运行时输入文件，需要已经存在于板子的 rootfs 中，或者由镜像/rootfs 构建流程额外提供。

本仓库提供的 Orange Pi 5 Plus AxVisor VM 配置位于：

- `configs/axvisor/orangepi-5-plus/build-aarch64-unknown-none-softfloat.toml`
- `configs/axvisor/orangepi-5-plus/linux-axivc-publisher.toml`
- `configs/axvisor/orangepi-5-plus/zephyr-axivc-subscriber.toml`
- `configs/axvisor/orangepi-5-plus/uboot-local-ttyUSB0.toml`

### 1. 构建产物

使用脚本一键构建 Orange Pi 5 Plus 硬件测试所需的 Linux 用户态程序、Linux 内核驱动和 Zephyr 客户机镜像：

```bash
cd <ivc-sdk>
./scripts/build-orangepi-artifacts.sh
```

脚本会根据自身位置定位 `ivc-sdk` 仓库根目录，不依赖固定的本地路径。默认会完成：

- 准备 Orange Pi Linux 内核构建目录，用于构建 `axvisor.ko`。
- 构建和 `axvisor.ko` 匹配的 Linux 客户机内核镜像。
- 构建 Linux 用户态程序和 `axvisor.ko`。
- 构建 Orange Pi 5 Plus Zephyr 订阅端镜像。

默认构建产物为：

- `driver/axvisor.ko`
- `build/examples/axivc-pub`
- `build/orangepi/linux/orangepi-5-plus`
- `build/zephyr-orangepi/subscriber/zephyr/zephyr.bin`

脚本默认使用本仓库下的 `.deps/` 和 `build/` 目录保存依赖和构建产物，换到另一台机器后仍然可以直接执行。

Orange Pi 5 Plus 的 Linux 内核默认对齐 `tgosimages` 的构建方式：

- `orangepi-build` 版本：`a616d6f7cf06fcc2e708191930f5aa9eb2193115`
- `BOARD=orangepi5plus`
- `BRANCH=current`
- 内核分支：`orange-pi-6.1-rk35xx`
- 内核配置：`configs/orangepi/linux-rockchip-rk3588-current.config`
- 期望内核版本：`6.1.99-rockchip-rk3588`

因此默认构建时不需要连接开发板获取 `/boot/config-*`，也不需要拉取 `orangepi-build`。脚本只会拉取实际用于编译 Linux 客户机内核和 `axvisor.ko` 的 `linux-orangepi` 内核源码。只有在开发板运行的内核已经和默认版本不一致时，才需要显式指定 `KERNEL_CONFIG` 或 `KERNEL_CONFIG_SOURCE=board`。

下面这些命令是不同场景下的执行方式，不需要全部执行；选择符合当前环境的一条运行即可：

```bash
# 方式 1：使用默认 tgosimages/Orange Pi 配置构建
./scripts/build-orangepi-artifacts.sh

# 方式 2：使用本机已有的内核配置文件
KERNEL_CONFIG=/path/to/config-6.1.99-rockchip-rk3588 \
  ./scripts/build-orangepi-artifacts.sh

# 方式 3：使用本机已有的 Orange Pi Linux 内核源码树，但仍使用默认 Orange Pi 配置
KDIR=/path/to/linux-orangepi \
  ./scripts/build-orangepi-artifacts.sh

# 方式 4：使用已经准备好的内核源码树和其中已有的 .config
KDIR=/path/to/prepared-linux KERNEL_CONFIG_SOURCE=existing \
  ./scripts/build-orangepi-artifacts.sh

# 方式 5：使用本机已有的 Zephyr 源码树
ZEPHYR_BASE=/path/to/zephyr \
  ./scripts/build-orangepi-artifacts.sh

# 方式 6：开发板内核和默认版本不一致时，才从开发板获取 config
KERNEL_CONFIG_SOURCE=board BOARD_SSH=root@192.168.1.20 \
  ./scripts/build-orangepi-artifacts.sh

# 方式 7：需要重新从 orangepi-build 获取 config 时才使用
KERNEL_CONFIG_SOURCE=orangepi-build \
  ./scripts/build-orangepi-artifacts.sh
```

复制到板子之前，可以先检查模块的内核版本：

```bash
modinfo driver/axvisor.ko | grep vermagic
```

输出应和 Linux 客户机内核版本一致，例如：

```text
vermagic:       6.1.99-rockchip-rk3588 SMP mod_unload aarch64
```

关键构建产物为：

- `driver/axvisor.ko`
- `build/examples/axivc-pub`
- `build/orangepi/linux/orangepi-5-plus`
- `build/zephyr-orangepi/subscriber/zephyr/zephyr.bin`

Orange Pi AxVisor 配置中期望的 Zephyr 入口地址为：

```text
0x4000100c
```

可以用下面的命令确认入口地址：

```bash
.deps/zephyr-sdk/bin/aarch64-zephyr-elf-readelf -h \
  build/zephyr-orangepi/subscriber/zephyr/zephyr.elf | grep Entry
```

### 2. 复制文件到开发板

下面的示例使用当前测试板子的地址和账号：

- 板子 IP：`10.3.10.35`
- 用户名：`root`
- 密码：`root`

复制 Linux 驱动、发布端程序、Linux 客户机内核镜像和 Zephyr 镜像：

```bash
cd <ivc-sdk>

scp driver/axvisor.ko build/examples/axivc-pub root@10.3.10.35:/root/
scp build/orangepi/linux/orangepi-5-plus \
  root@10.3.10.35:/guest/linux/orangepi-5-plus
scp build/zephyr-orangepi/subscriber/zephyr/zephyr.bin \
  root@10.3.10.35:/guest/zephyr/zephyr.bin
```

确认 Linux 客户机内核镜像、`axvisor.ko`、发布端程序和 Zephyr 镜像都已经复制到位：

```bash
ssh root@10.3.10.35

mkdir -p /guest/linux /guest/zephyr

sync

ls -l /root/axvisor.ko /root/axivc-pub \
  /guest/linux/orangepi-5-plus \
  /guest/linux/initramfs.cpio \
  /guest/zephyr/zephyr.bin

modinfo /root/axvisor.ko | grep vermagic
```

### 3. 运行 AxVisor 硬件测试

将 Orange Pi 串口连接到构建主机。当前测试使用的串口设备为 `/dev/ttyUSB0`，波特率为 `1500000`。

当前硬件测试仍然使用相邻 `tgoskits` 仓库中的 AxVisor 构建和 U-Boot 自动化能力；客户机镜像、用户态程序以及 VM 配置来自本仓库。

在 `tgoskits` 仓库中执行：

```bash
cd <tgoskits>

cargo xtask axvisor uboot \
  --config <ivc-sdk>/configs/axvisor/orangepi-5-plus/build-aarch64-unknown-none-softfloat.toml \
  --uboot-config <ivc-sdk>/configs/axvisor/orangepi-5-plus/uboot-local-ttyUSB0.toml
```

同时出现以下两个成功标记时，测试通过：

```text
AXIVC Zephyr subscriber done
linux axivc publisher finished
```

一次成功运行中应能看到类似日志：

```text
VM[1] boot success
VM[2] boot success
AXIVC publisher ready key=0x100 size=65536
AXIVC published: hello1
AXIVC Zephyr subscriber seq=1 msg=hello1
AXIVC Zephyr subscriber seq=5 msg=hello5
AXIVC Zephyr subscriber done
linux axivc publisher finished
```

### 4. 常见问题

- `version magic ... should be ...`：`axvisor.ko` 使用了错误的内核版本构建。需要使用和 `/guest/linux/orangepi-5-plus` 匹配的 `KDIR` 重新构建。
- `/guest/zephyr/zephyr.bin` 找不到：没有把 Zephyr 构建产物复制到板子的 `/guest/zephyr/zephyr.bin`。
- 出现 `host INTID ... already assigned` 之类的 Zephyr VM 中断冲突：Zephyr 客户机必须使用 `guest_type = "virtualized"`，不能使用 passthrough。
- Linux 在发布通道时 oops 到 `__memset`：共享内存不能被当作普通设备内存映射。当前驱动使用 `memremap()` 映射共享区，并在 AXIVC ring 层做 cache 维护。
- Linux 已经发布通道但 Zephyr 订阅端超时：确认 Zephyr 镜像已经用 `CONFIG_AXIVC_FALLBACK_POLL_MS=100` 重新构建，并且最新的 `axvisor.ko`、`axivc-pub` 和 `zephyr.bin` 都已经复制到板子上。

## 安装

```bash
make install PREFIX=/usr/local
```

应用程序可以这样构建：

```bash
gcc app.c $(pkg-config --cflags --libs axivc) -o app
```

## Zephyr 模块

将本仓库作为 Zephyr 模块加入后，启用：

```text
CONFIG_AXIVC=y
```

通用 Zephyr 实现位于 `zephyr/drivers/virt/axivc`。板级或 SoC 代码需要提供 `zephyr/include/axivc/zephyr_platform.h` 中声明的钩子函数，用于 AxVisor hypercall、GPA 映射、对端通知和 cache 维护。在这些钩子函数没有实现之前，默认弱符号钩子会返回 `-ENOSYS`。

示例位于：

- `zephyr/samples/axivc/publisher`
- `zephyr/samples/axivc/subscriber`
- `zephyr/samples/axivc/pingpong`

构建所有 Zephyr 示例：

```bash
make zephyr-samples
```

`scripts/build-zephyr-sample.sh` 每次构建前都会检查 `ZEPHYR_BASE`。如果该路径不是 Zephyr 源码树，脚本会把 Zephyr 从 `ZEPHYR_REPO_URL` 拉取到这个本地路径，切换到 `ZEPHYR_REF`，然后使用默认 `python3` 构建。

默认情况下，Zephyr 工具链也放在本仓库本地。如果 `.deps/zephyr-sdk/bin/aarch64-zephyr-elf-gcc` 不存在，构建脚本会把 aarch64 Zephyr SDK 工具链压缩包下载到 `.deps/zephyr-sdk`。这个工具链包比完整 Zephyr SDK GNU 套件小很多，也避免依赖其他本地仓库里的工具链。

`patches/zephyr/` 下的 Zephyr 补丁会自动应用到本地 Zephyr 源码树。如果外部 Zephyr 源码树已经手动打过补丁，可以设置 `ZEPHYR_APPLY_PATCHES=0` 禁用自动补丁。

常用覆盖参数：

```bash
make zephyr-publisher
make zephyr-subscriber
make zephyr-pingpong

ZEPHYR_BASE=/opt/src/zephyr make zephyr-publisher
ZEPHYR_REPO_URL=https://github.com/zephyrproject-rtos/zephyr.git \
ZEPHYR_REF=30bef2a126198f73ecc1f8a90590579e03379b18 \
make zephyr-samples
```

## 手动 Rootfs 测试

`ivc-sdk` 可以构建并整理手动 AxVisor/QEMU 测试所需的文件：

```bash
make artifacts KDIR=/path/to/target/linux/build
make stage-rootfs
```

整理好的 rootfs 覆盖目录会输出到 `dist/rootfs/`。可以把它复制到已经挂载的 AxVisor Linux rootfs：

```bash
sudo cp -a dist/rootfs/* /mnt/axvisor-rootfs/
```

完整手动流程见 `docs/manual-rootfs-qemu-test.md`。
