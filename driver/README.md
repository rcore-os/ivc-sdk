# AXIVC kernel driver

## Build

```bash
make -C driver CROSS_COMPILE=aarch64-linux-gnu- ARCH=arm64 KDIR=/PATH/TO/linux-5.10.198
```

or from the SDK root:

```bash
make driver KERNEL_CROSS_COMPILE=aarch64-linux-gnu- ARCH=arm64 KDIR=/PATH/TO/linux-5.10.198
```

## Copy to guest

```bash
scp -P 5555 driver/axvisor.ko root@localhost:
```

## Smoke test

```bash
make CROSS=aarch64-linux-musl- all
scp -P 5555 build/examples/axivc-pub build/examples/axivc-sub build/examples/axivc-pingpong root@localhost:
ssh -p 5555 root@localhost
insmod axvisor.ko
```
