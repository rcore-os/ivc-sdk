# AXIVC SDK 架构与用户态使用指南

本文介绍 `ivc-sdk` 的整体架构层次，以及应用如何通过用户态 API 使用 AxVisor 提供的虚拟机间共享内存通信能力。

## 1. 整体目标

`ivc-sdk` 负责把 AxVisor 底层的 IVC 共享内存通道包装成稳定、简单的 SDK：

- Linux 客户机中，应用不直接操作 hypercall 和共享内存布局，而是通过 `libaxivc` 调用 `axivc_publish()`、`axivc_subscribe()`、`axivc_send()`、`axivc_recv()`。
- Zephyr 客户机中，示例和应用使用同一套公开头文件 `include/axivc/axivc.h`，底层由 Zephyr glue 和平台 hook 对接 AxVisor。
- Linux 和 Zephyr 共同使用 `include/uapi/axivc_region.h` 中定义的共享内存 ABI，保证双方看到的 ring、slot 和 header 布局一致。

## 2. 架构层次

```text
应用层
  Linux app / Zephyr app
  调用 axivc_publish / axivc_subscribe / axivc_send / axivc_recv

SDK 层
  Linux: src/axivc.c + include/axivc/axivc.h
  Zephyr: zephyr/drivers/virt/axivc/axivc_zephyr.c + include/axivc/axivc.h

系统适配层
  Linux: driver/axvisor.ko，提供 /dev/axivc 和每个 channel 的字符设备
  Zephyr: zephyr_platform hook，负责 publish/subscribe/notify/map/cache

ABI 层
  include/uapi/axivc_region.h
  定义共享内存 header、双向 ring、slot、payload 大小和版本号

Hypervisor 层
  AxVisor
  负责创建共享内存区域、维护通道元信息、向不同客户机暴露同一个 IVC channel
```

### Linux 路径

Linux 侧的典型调用链为：

```text
Linux app
  -> libaxivc
    -> open("/dev/axivc")
    -> ioctl(IVC_PUBLISH_CHANNEL 或 IVC_SUBSCRIBE_CHANNEL)
    -> open(driver 返回的 channel device)
    -> read/write channel fd
      -> axvisor.ko
        -> AxVisor IVC 共享内存
```

Linux 应用只需要依赖：

- `include/axivc/axivc.h`
- `libaxivc.a` 或 `libaxivc.so`
- 运行时已经加载 `axvisor.ko`

### Zephyr 路径

Zephyr 侧的典型调用链为：

```text
Zephyr app
  -> include/axivc/axivc.h
  -> zephyr/drivers/virt/axivc/axivc_zephyr.c
  -> axivc_zephyr_platform_* hook
  -> AxVisor IVC 共享内存
```

Zephyr 通用层负责 ring 协议和收发逻辑；平台 hook 负责和具体 AxVisor 环境对接，例如 hypercall、GPA 映射、通知和 cache 维护。

## 3. 共享内存 ABI

共享内存 ABI 位于 `include/uapi/axivc_region.h`。当前 v2 ABI 的核心结构为：

- `struct axivc_region`：一个 channel 对应的共享内存区域。
- `struct axivc_region_header`：magic、version、region_size、ring offset 等元数据。
- `struct axivc_ring`：固定槽位的单生产者单消费者 ring。
- `struct axivc_message_slot`：单条消息槽位。

当前默认参数：

```text
AXIVC_REGION_VERSION      = 2
AXIVC_SLOT_PAYLOAD_SIZE   = 48 bytes
AXIVC_RING_CAPACITY       = 16
AXIVC_REGION_SIZE         = 2240 bytes
```

每个 channel 有两个方向的 ring：

- `publisher_to_subscriber`
- `subscriber_to_publisher`

因此 publisher 可以向 subscriber 发送消息，subscriber 也可以向 publisher 回发 ack 或响应。

## 4. 用户态 API

公开 API 位于 `include/axivc/axivc.h`：

```c
axivc_channel_t *axivc_publish(uint64_t key, size_t channel_size);

axivc_channel_t *axivc_subscribe(
	uint64_t publisher_vm_id, uint64_t key, int timeout_ms);

int axivc_send(
	axivc_channel_t *channel, const void *buf, size_t len, int timeout_ms);

int axivc_recv(
	axivc_channel_t *channel, void *buf, size_t cap, size_t *out_len,
	int timeout_ms);

int axivc_close(axivc_channel_t *channel);
const char *axivc_strerror(int err);
```

### 参数含义

`axivc_publish(key, channel_size)`：

- `key`：channel key，同一 publisher VM 内用于标识一个逻辑通道。订阅方必须使用相同 key。
- `channel_size`：请求创建的共享内存通道大小。当前 ABI 实际使用固定 v2 region 布局，示例使用 `64 * 1024`，给后续扩展和对齐留空间。

`axivc_subscribe(publisher_vm_id, key, timeout_ms)`：

- `publisher_vm_id`：发布该 channel 的 VM ID。
- `key`：要订阅的 channel key。
- `timeout_ms`：等待 channel 出现的超时时间。`0` 表示只尝试一次，负数表示一直等待。

`axivc_send(channel, buf, len, timeout_ms)`：

- `len` 不能超过 `AXIVC_SLOT_PAYLOAD_SIZE`，当前为 48 字节。
- ring 满时会按 `timeout_ms` 重试。
- 成功返回 `0`，失败返回负 errno。

`axivc_recv(channel, buf, cap, out_len, timeout_ms)`：

- `cap` 是接收缓冲区大小。
- `out_len` 返回实际收到的消息长度。
- ring 空时会按 `timeout_ms` 等待。
- 成功返回 `0`，失败返回负 errno。

## 5. Linux 用户态最小示例

### Publisher

```c
#include <axivc/axivc.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
	axivc_channel_t *ch = axivc_publish(0x100, 64 * 1024);
	if (!ch) {
		perror("axivc_publish");
		return 1;
	}

	const char *msg = "hello";
	int ret = axivc_send(ch, msg, strlen(msg), 1000);
	if (ret < 0) {
		fprintf(stderr, "axivc_send failed: %s\n", axivc_strerror(ret));
		axivc_close(ch);
		return 1;
	}

	axivc_close(ch);
	return 0;
}
```

### Subscriber

```c
#include <axivc/axivc.h>
#include <uapi/axivc_region.h>
#include <stdio.h>

int main(void)
{
	char buf[AXIVC_SLOT_PAYLOAD_SIZE + 1];
	size_t len = 0;

	axivc_channel_t *ch = axivc_subscribe(1, 0x100, 60000);
	if (!ch) {
		perror("axivc_subscribe");
		return 1;
	}

	int ret = axivc_recv(ch, buf, AXIVC_SLOT_PAYLOAD_SIZE, &len, 60000);
	if (ret < 0) {
		fprintf(stderr, "axivc_recv failed: %s\n", axivc_strerror(ret));
		axivc_close(ch);
		return 1;
	}

	buf[len] = '\0';
	printf("received: %s\n", buf);

	axivc_close(ch);
	return 0;
}
```

## 6. 构建和链接

构建 SDK 用户态库和示例程序：

```bash
make linux-app CROSS=aarch64-linux-musl-
```

产物：

```text
build/libaxivc.a
build/libaxivc.so
build/examples/axivc-pub
build/examples/axivc-sub
build/examples/axivc-pingpong
```

如果直接编译自己的应用，可以使用静态库：

```bash
aarch64-linux-musl-gcc \
  -I/path/to/ivc-sdk/include \
  -static -o my_pub my_pub.c \
  /path/to/ivc-sdk/build/libaxivc.a
```

C++ 程序使用同一个 C API：

```bash
aarch64-linux-musl-g++ \
  -I/path/to/ivc-sdk/include \
  -static -fno-exceptions -fno-rtti \
  -o my_pub my_pub.cpp \
  /path/to/ivc-sdk/build/libaxivc.a
```

## 7. 运行前提

Linux 客户机中运行用户态程序前，需要满足：

1. 当前 Linux 内核已经加载匹配版本的 `axvisor.ko`。
2. `/dev/axivc` 已经由驱动创建。
3. AxVisor VM 配置中已经为对应 VM 暴露 `ivc-channel` 虚拟设备。
4. publisher 和 subscriber 使用一致的 `publisher_vm_id` 和 `key`。
5. 用户态程序架构和客户机内核一致，例如 Orange Pi 5 Plus Linux guest 应使用 AArch64 ELF。

常用检查命令：

```bash
file /usr/bin/axivc-pub
readelf -h /usr/bin/axivc-pub | grep Machine
ls -l /dev/axivc
modinfo /root/ivc-sdk/axvisor.ko | grep vermagic
```

正确的 AArch64 用户态程序应显示：

```text
Machine: AArch64
```

## 8. 示例程序约定

仓库内示例位于 `examples/`，使用固定 demo 配置：

```c
#include <axivc/demo_config.h>
```

默认值：

```text
AXIVC_DEMO_PUBLISHER_VM_ID = 1
AXIVC_DEMO_CHANNEL_KEY     = 0x100
AXIVC_DEMO_CHANNEL_SIZE    = 64 KiB
AXIVC_DEMO_TIMEOUT_MS      = 60000
AXIVC_DEMO_MESSAGE_COUNT   = 5
```

因此示例程序不需要运行时传入 channel 参数：

```bash
axivc-pub
axivc-sub
axivc-pingpong
```

## 9. 错误处理建议

SDK 函数返回负 errno 风格错误码。应用中建议统一使用：

```c
if (ret < 0)
	fprintf(stderr, "AXIVC failed: %s\n", axivc_strerror(ret));
```

常见错误：

- `-ETIMEDOUT`：订阅方等待 publisher 超时，或 ring 长时间满/空。
- `-EMSGSIZE`：单条消息超过 `AXIVC_SLOT_PAYLOAD_SIZE`。
- `-EAGAIN`：底层 ring 暂时不可读或不可写，SDK 会根据 timeout 自动重试。
- `-ENOENT`：目标 channel 不存在。
- `-EPROTO`：共享内存 header 或 ABI 版本不匹配。

## 10. 扩展新应用的推荐步骤

1. 确认通信拓扑：哪个 VM 是 publisher，哪个 VM 是 subscriber。
2. 分配稳定的 channel key，例如 `0x100`、`0x101`。
3. publisher 调用 `axivc_publish(key, 64 * 1024)`。
4. subscriber 调用 `axivc_subscribe(publisher_vm_id, key, timeout_ms)`。
5. 双方使用 `axivc_send()` 和 `axivc_recv()` 收发不超过 48 字节的消息。
6. 退出时调用 `axivc_close()` 释放 channel。

如果后续需要更大的消息，可以在应用层自行分片，或者扩展 ABI 中的 slot payload 和 region 布局；扩展 ABI 前应同步更新 `include/uapi/axivc_region.h`、Linux driver、Linux SDK 和 Zephyr glue。
